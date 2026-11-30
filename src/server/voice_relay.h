#ifndef ISAC_VOICE_RELAY_H
#define ISAC_VOICE_RELAY_H

/* Server side of voice: one UDP socket. Each packet from a client is sent
 * on to every other client. The server never decodes the audio. */

#include "state.h"

typedef struct {
    int fd;
} voice_relay_t;

int  voice_relay_init(voice_relay_t *v, int port);
void voice_relay_close(voice_relay_t *v);

/* Read one UDP packet and forward it. An empty packet only tells us the
 * client's UDP address. */
void voice_relay_handle(voice_relay_t *v, state_t *s);

#endif
