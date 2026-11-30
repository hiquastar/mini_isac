#ifndef ISAC_STATE_H
#define ISAC_STATE_H

/* The list of connected clients. A fixed array keeps it simple: no
 * malloc, and a slot is free when in_use is false. */

#include <stdbool.h>
#include <stddef.h>
#include <netinet/in.h>

#include "protocol.h"

#define MAX_CLIENTS   16
#define RSSI_WINDOW   20    /* last 20 readings = 4 seconds at 5 per second */
#define IDENTITY_LEN  256
#define MAC_LEN       18
#define IP_LEN        64

typedef struct {
    bool in_use;
    unsigned char identity[IDENTITY_LEN];   /* ZeroMQ ROUTER identity */
    size_t identity_len;
    char name[ISAC_NAME_LEN];
    char mac[MAC_LEN];                      /* lower case, "aa:bb:..." */
    char ip[IP_LEN];                        /* from the TCP connection */
    double last_ping;                       /* time_now() of last message */

    bool has_udp;                           /* voice address known? */
    struct sockaddr_in udp_addr;

    int rssi[RSSI_WINDOW];                  /* ring buffer of dBm values */
    int rssi_count;
    int rssi_next;
    bool rssi_fresh;                        /* new reading since last check */
    double last_alert;
} client_t;

typedef struct {
    client_t clients[MAX_CLIENTS];
} state_t;

typedef void (*client_cb)(const client_t *c, void *ctx);

void state_init(state_t *s);

/* Returns the new client, or NULL when the server is full. */
client_t *state_add_client(state_t *s, const unsigned char *identity, size_t identity_len,
                           const char *name, const char *mac, const char *ip, double now);

client_t *state_find_by_identity(state_t *s, const unsigned char *identity, size_t identity_len);
client_t *state_find_by_mac(state_t *s, const char *mac);
client_t *state_find_by_ip(state_t *s, const char *ip);

void state_remove(state_t *s, client_t *c);

/* Remove clients that sent nothing for timeout seconds. on_removed is
 * called for each one before it is cleared. Returns how many. */
int state_prune_dead(state_t *s, double now, double timeout, client_cb on_removed, void *ctx);

int state_count(const state_t *s);

/* RSSI ring buffer helpers. */
void   client_push_rssi(client_t *c, int dbm);
int    client_last_rssi(const client_t *c);
double client_rssi_std(const client_t *c);

#endif
