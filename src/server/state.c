#include "state.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

void state_init(state_t *s)
{
    memset(s, 0, sizeof *s);
}

/* Names end up in CSV files and in "a,b" lists, so swap out ',' and '|'. */
static void clean_name(char *name)
{
    for (char *p = name; *p; p++) {
        if (*p == ',' || *p == '|' || iscntrl((unsigned char)*p))
            *p = '_';
    }
}

client_t *state_add_client(state_t *s, const unsigned char *identity, size_t identity_len,
                           const char *name, const char *mac, const char *ip, double now)
{
    if (identity_len == 0 || identity_len > IDENTITY_LEN)
        return NULL;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use)
            continue;

        memset(c, 0, sizeof *c);
        c->in_use = true;
        memcpy(c->identity, identity, identity_len);
        c->identity_len = identity_len;
        snprintf(c->name, sizeof c->name, "%s", name);
        clean_name(c->name);
        snprintf(c->mac, sizeof c->mac, "%s", mac);
        for (char *p = c->mac; *p; p++)
            *p = (char)tolower((unsigned char)*p);
        snprintf(c->ip, sizeof c->ip, "%s", ip);
        c->last_ping = now;
        c->last_alert = -1e9;   /* so the first alert is not held back */
        return c;
    }
    return NULL;
}

client_t *state_find_by_identity(state_t *s, const unsigned char *identity, size_t identity_len)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use && c->identity_len == identity_len &&
            memcmp(c->identity, identity, identity_len) == 0)
            return c;
    }
    return NULL;
}

client_t *state_find_by_mac(state_t *s, const char *mac)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use && strcmp(c->mac, mac) == 0)
            return c;
    }
    return NULL;
}

client_t *state_find_by_ip(state_t *s, const char *ip)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use && strcmp(c->ip, ip) == 0)
            return c;
    }
    return NULL;
}

void state_remove(state_t *s, client_t *c)
{
    (void)s;
    memset(c, 0, sizeof *c);
}

int state_prune_dead(state_t *s, double now, double timeout, client_cb on_removed, void *ctx)
{
    int removed = 0;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use && now - c->last_ping > timeout) {
            if (on_removed)
                on_removed(c, ctx);
            state_remove(s, c);
            removed++;
        }
    }
    return removed;
}

int state_count(const state_t *s)
{
    int n = 0;
    for (int i = 0; i < MAX_CLIENTS; i++)
        n += s->clients[i].in_use ? 1 : 0;
    return n;
}

void client_push_rssi(client_t *c, int dbm)
{
    c->rssi[c->rssi_next] = dbm;
    c->rssi_next = (c->rssi_next + 1) % RSSI_WINDOW;
    if (c->rssi_count < RSSI_WINDOW)
        c->rssi_count++;
}

int client_last_rssi(const client_t *c)
{
    if (c->rssi_count == 0)
        return 0;
    return c->rssi[(c->rssi_next + RSSI_WINDOW - 1) % RSSI_WINDOW];
}

/* Standard deviation of the readings in the buffer. A still room gives a
 * steady signal (small std). A person walking through the path makes it
 * jump around (large std). */
double client_rssi_std(const client_t *c)
{
    if (c->rssi_count < 2)
        return 0.0;

    double sum = 0.0;
    for (int i = 0; i < c->rssi_count; i++)
        sum += c->rssi[i];
    double mean = sum / c->rssi_count;

    double sq = 0.0;
    for (int i = 0; i < c->rssi_count; i++)
        sq += (c->rssi[i] - mean) * (c->rssi[i] - mean);
    return sqrt(sq / c->rssi_count);
}
