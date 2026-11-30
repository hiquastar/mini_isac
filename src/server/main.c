/* isac_server: chat relay, voice relay and RSSI motion sensing.
 * One event loop, no threads. zmq_poll() waits on the ROUTER socket, and
 * every 200 ms a timer tick does the periodic work. */

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "net.h"
#include "protocol.h"
#include "sensing.h"
#include "state.h"
#include "version.h"
#include "voice_relay.h"

#define TICK_SECONDS     0.2
#define CLIENT_TIMEOUT   3.0   /* no PING for this long means the client left */
#define SERVER_NAME      "server"
#define RSSI_CSV         "logs/rssi.csv"

typedef struct {
    const char *iface;       /* NULL means no motion sensing */
    double threshold;
} options_t;

typedef struct {
    net_t net;
    state_t state;
    voice_relay_t voice;
    sensing_t sensing;
    bool sensing_on;
} server_t;

static void usage(void)
{
    printf("usage: isac_server [--iface IFACE] [--threshold DB] [--version]\n"
           "  --iface      WiFi interface of the hotspot, turns on motion sensing\n"
           "  --threshold  RSSI std in dB that counts as motion (default 3.0)\n");
}

/* The interface name goes into a shell command, so allow only safe
 * characters. */
static bool iface_name_ok(const char *s)
{
    if (s == NULL || *s == '\0' || strlen(s) > 15)
        return false;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-' && *s != '.')
            return false;
    }
    return true;
}

/* Returns 0 to run, 1 to exit with success, -1 on bad arguments. */
static int parse_args(int argc, char **argv, options_t *opt)
{
    opt->iface = NULL;
    opt->threshold = 3.0;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(arg, "--version") == 0) {
            print_version("isac_server");
            return 1;
        } else if (strcmp(arg, "--help") == 0) {
            usage();
            return 1;
        } else if (strcmp(arg, "--iface") == 0 && next) {
            opt->iface = next;
            i++;
        } else if (strcmp(arg, "--threshold") == 0 && next) {
            opt->threshold = atof(next);
            i++;
        } else {
            usage();
            return -1;
        }
    }
    if (opt->iface != NULL && !iface_name_ok(opt->iface)) {
        fprintf(stderr, "bad interface name: %s\n", opt->iface);
        return -1;
    }
    if (opt->threshold <= 0.0) {
        fprintf(stderr, "threshold must be above 0\n");
        return -1;
    }
    return 0;
}

static void send_system(server_t *srv, const unsigned char *id, size_t id_len, const char *text)
{
    msg_t m;
    msg_init(&m, MSG_SYSTEM, SERVER_NAME, text);
    net_send_to(&srv->net, id, id_len, &m);
}

static void broadcast_system(server_t *srv, const client_t *except, const char *text)
{
    msg_t m;
    msg_init(&m, MSG_SYSTEM, SERVER_NAME, text);
    net_broadcast(&srv->net, &srv->state, &m, except);
}

/* "Welcome Danny. Online: Danny, Hieu" */
static void send_welcome(server_t *srv, const client_t *c)
{
    char text[ISAC_PAYLOAD_LEN];
    size_t used = (size_t)snprintf(text, sizeof text, "Welcome %s. Online:", c->name);

    const char *sep = " ";
    for (int i = 0; i < MAX_CLIENTS && used < sizeof text; i++) {
        const client_t *o = &srv->state.clients[i];
        if (o->in_use) {
            used += (size_t)snprintf(text + used, sizeof text - used, "%s%s", sep, o->name);
            sep = ", ";
        }
    }
    send_system(srv, c->identity, c->identity_len, text);
}

/* HELLO payload is "name,mac". The name may not hold a comma, so split at
 * the last one. */
static void handle_hello(server_t *srv, client_t *c, const net_in_t *in, double now)
{
    char name[ISAC_NAME_LEN];
    char mac[MAC_LEN] = "";
    const char *payload = in->msg.payload;
    const char *comma = strrchr(payload, ',');

    /* Too long names and MACs are cut to fit. */
    int name_len = comma != NULL ? (int)(comma - payload) : (int)strlen(payload);
    if (name_len > (int)sizeof name - 1)
        name_len = (int)sizeof name - 1;
    snprintf(name, sizeof name, "%.*s", name_len, payload);
    if (comma != NULL)
        snprintf(mac, sizeof mac, "%.*s", (int)sizeof mac - 1, comma + 1);
    if (name[0] == '\0')
        snprintf(name, sizeof name, "%s", in->msg.sender);

    if (c != NULL) {
        /* Same client again, for example after a quick restart. */
        c->last_ping = now;
        send_welcome(srv, c);
        return;
    }

    c = state_add_client(&srv->state, in->identity, in->identity_len, name, mac, in->ip, now);
    if (c == NULL) {
        send_system(srv, in->identity, in->identity_len, "Server is full, try later");
        return;
    }
    log_info("%s joined from %s (MAC %s), %d online", c->name, c->ip, c->mac,
             state_count(&srv->state));
    send_welcome(srv, c);

    char text[ISAC_PAYLOAD_LEN];
    snprintf(text, sizeof text, "%s joined", c->name);
    broadcast_system(srv, c, text);
}

static void handle_message(server_t *srv, const net_in_t *in, double now)
{
    client_t *c = state_find_by_identity(&srv->state, in->identity, in->identity_len);

    if (in->msg.type == MSG_HELLO) {
        handle_hello(srv, c, in, now);
        return;
    }
    if (c == NULL) {
        /* We do not know this client, maybe it timed out. Ask it to send
         * HELLO again instead of dropping it silently. */
        send_system(srv, in->identity, in->identity_len, ISAC_REJOIN);
        return;
    }

    c->last_ping = now;   /* any message proves the client is alive */

    if (in->msg.type == MSG_CHAT) {
        log_info("[%s] %s", c->name, in->msg.payload);
        msg_t out;
        msg_init(&out, MSG_CHAT, c->name, in->msg.payload);
        net_broadcast(&srv->net, &srv->state, &out, c);
    }
    /* PING needs nothing more. ALERT and SYSTEM only go server -> client. */
}

static void on_client_left(const client_t *c, void *ctx)
{
    server_t *srv = ctx;
    char text[ISAC_PAYLOAD_LEN];

    snprintf(text, sizeof text, "%s left", c->name);
    log_info("%s", text);
    broadcast_system(srv, c, text);
}

static void on_tick(server_t *srv, double now)
{
    state_prune_dead(&srv->state, now, CLIENT_TIMEOUT, on_client_left, srv);

    if (!srv->sensing_on)
        return;
    int readings = rssi_read_all(&srv->sensing, &srv->state);
    if (readings <= 0 && state_count(&srv->state) > 0 && !srv->sensing.warned) {
        srv->sensing.warned = true;
        log_warn("no RSSI readings from 'iw dev %s station dump'. Is the hotspot on %s, "
                 "and do the client MACs match? Some systems need sudo for iw.",
                 srv->sensing.iface, srv->sensing.iface);
    }
    motion_update(&srv->sensing, &srv->state, &srv->net, now);
}

int main(int argc, char **argv)
{
    options_t opt;
    int rc = parse_args(argc, argv, &opt);
    if (rc != 0)
        return rc > 0 ? 0 : 1;

    server_t srv;
    memset(&srv, 0, sizeof srv);
    state_init(&srv.state);
    if (net_init(&srv.net, ISAC_CHAT_PORT) != 0)
        return 1;
    if (voice_relay_init(&srv.voice, ISAC_VOICE_PORT) != 0) {
        net_close(&srv.net);
        return 1;
    }

    print_version("isac_server");
    log_info("chat on TCP port %d, voice on UDP port %d", ISAC_CHAT_PORT, ISAC_VOICE_PORT);

    if (opt.iface != NULL) {
        sensing_init(&srv.sensing, opt.iface, opt.threshold, RSSI_CSV);
        srv.sensing_on = true;
        log_info("motion sensing on %s, threshold %.1f dB, log %s",
                 opt.iface, opt.threshold, RSSI_CSV);
    } else {
        log_info("motion sensing off (start with --iface to turn it on)");
    }

    /* One poll over the ZeroMQ socket and the plain UDP socket. */
    zmq_pollitem_t items[2];
    memset(items, 0, sizeof items);
    items[0].socket = net_socket(&srv.net);
    items[0].events = ZMQ_POLLIN;
    items[1].fd = srv.voice.fd;
    items[1].events = ZMQ_POLLIN;

    double next_tick = time_now() + TICK_SECONDS;

    /* CZMQ sets zsys_interrupted when Ctrl+C is pressed. */
    while (!zsys_interrupted) {
        double wait = next_tick - time_now();
        long wait_ms = wait > 0 ? (long)(wait * 1000) : 0;

        if (zmq_poll(items, 2, wait_ms) < 0)
            continue;   /* interrupted by a signal, loop checks the flag */

        double now = time_now();
        if (items[0].revents & ZMQ_POLLIN) {
            while (net_has_message(&srv.net)) {
                net_in_t in;
                if (net_recv(&srv.net, &in) == 0)
                    handle_message(&srv, &in, now);
            }
        }
        if (items[1].revents & ZMQ_POLLIN)
            voice_relay_handle(&srv.voice, &srv.state);
        if (now >= next_tick) {
            on_tick(&srv, now);
            next_tick = now + TICK_SECONDS;
        }
    }

    log_info("shutting down");
    broadcast_system(&srv, NULL, "Server is shutting down");
    if (srv.sensing_on)
        sensing_close(&srv.sensing);
    voice_relay_close(&srv.voice);
    net_close(&srv.net);
    return 0;
}
