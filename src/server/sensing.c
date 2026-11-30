#include "sensing.h"

#include <ctype.h>
#include <string.h>

#include "log.h"

int sensing_init(sensing_t *s, const char *iface, double threshold, const char *csv_path)
{
    memset(s, 0, sizeof *s);
    snprintf(s->iface, sizeof s->iface, "%s", iface);
    s->threshold = threshold;

    s->csv = csv_open(csv_path, "timestamp,name,mac,rssi,std,motion");
    if (s->csv == NULL)
        log_warn("could not open %s, readings will not be saved", csv_path);
    return 0;
}

void sensing_close(sensing_t *s)
{
    if (s->csv != NULL)
        fclose(s->csv);
    s->csv = NULL;
}

/* iw prints one block per station:
 *   Station aa:bb:cc:dd:ee:ff (on wlp2s0)
 *           ...
 *           signal:         -45 [-47, -48] dBm
 *           signal avg:     -46 [-48, -49] dBm
 * We want the "signal:" line, the level of the last packet. */
int rssi_read_all(sensing_t *s, state_t *st)
{
    char cmd[96];
    char line[256];
    client_t *current = NULL;
    int readings = 0;

    snprintf(cmd, sizeof cmd, "iw dev %s station dump 2>/dev/null", s->iface);
    FILE *p = popen(cmd, "r");
    if (p == NULL)
        return -1;

    while (fgets(line, sizeof line, p)) {
        char mac[MAC_LEN];
        if (sscanf(line, "Station %17s", mac) == 1) {
            for (char *c = mac; *c; c++)
                *c = (char)tolower((unsigned char)*c);
            current = state_find_by_mac(st, mac);
            continue;
        }

        const char *t = line;
        while (*t == ' ' || *t == '\t')
            t++;
        int dbm;
        if (current != NULL && strncmp(t, "signal:", 7) == 0 &&
            sscanf(t + 7, "%d", &dbm) == 1) {
            client_push_rssi(current, dbm);
            current->rssi_fresh = true;
            current = NULL;
            readings++;
        }
    }
    pclose(p);
    return readings;
}

void motion_update(sensing_t *s, state_t *st, net_t *net, double now)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &st->clients[i];
        if (!c->in_use || !c->rssi_fresh)
            continue;
        c->rssi_fresh = false;

        double std = client_rssi_std(c);
        bool motion = c->rssi_count >= RSSI_MIN_SAMPLES && std > s->threshold;

        if (s->csv != NULL)
            fprintf(s->csv, "%.3f,%s,%s,%d,%.2f,%d\n", time_wall(), c->name, c->mac,
                    client_last_rssi(c), std, motion ? 1 : 0);

        /* The cooldown stops one walk from sending five alerts. */
        if (motion && now - c->last_alert >= ALERT_COOLDOWN) {
            c->last_alert = now;
            char text[ISAC_PAYLOAD_LEN];
            snprintf(text, sizeof text, "Motion detected near %s (std %.1f dB)", c->name, std);
            log_warn("%s", text);

            msg_t m;
            msg_init(&m, MSG_ALERT, "server", text);
            net_broadcast(net, st, &m, NULL);
        }
    }
    if (s->csv != NULL)
        fflush(s->csv);
}
