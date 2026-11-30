#ifndef ISAC_SENSING_H
#define ISAC_SENSING_H

/* Motion sensing from WiFi signal strength (RSSI).
 * The server is the WiFi hotspot, so the WiFi driver knows the signal
 * level of every connected client. A person walking between the server
 * and a client blocks and reflects the signal, so the level jumps around.
 * We measure that as the standard deviation of the last 20 readings. */

#include <stdbool.h>
#include <stdio.h>

#include "net.h"
#include "state.h"

#define RSSI_MIN_SAMPLES 10     /* need this many readings before judging */
#define ALERT_COOLDOWN   3.0    /* seconds between alerts for one client */

typedef struct {
    char iface[32];
    double threshold;           /* std in dB above which we call it motion */
    FILE *csv;
    bool warned;                /* told the user once that iw gave nothing */
} sensing_t;

int  sensing_init(sensing_t *s, const char *iface, double threshold, const char *csv_path);
void sensing_close(sensing_t *s);

/* Run "iw dev <iface> station dump" and add each station's signal to the
 * matching client. Returns the number of readings, or -1 on error. */
int rssi_read_all(sensing_t *s, state_t *st);

/* For every client with a new reading: compute the std, log a CSV line,
 * and broadcast an ALERT if it is above the threshold. */
void motion_update(sensing_t *s, state_t *st, net_t *net, double now);

#endif
