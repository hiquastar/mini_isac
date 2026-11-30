#ifndef ISAC_VOICE_H
#define ISAC_VOICE_H

/* Client side of voice. The SoX tools do the audio work:
 *   rec  reads the microphone and writes raw samples to us,
 *   play reads raw samples from us and plays them.
 * Format: 8000 samples per second, 16 bit, mono, no compression.
 * 20 ms of audio = 160 samples = 320 bytes = one UDP packet. */

#include <stdbool.h>
#include <stdio.h>
#include <netinet/in.h>

#define VOICE_FRAME 320

typedef struct {
    int fd;                        /* UDP socket */
    struct sockaddr_in server;
    FILE *rec;                     /* mic pipe, NULL when the mic is off */
    FILE *play;                    /* speaker pipe, opened on first packet */
    bool play_broken;              /* play failed once, stop trying */
    unsigned char frame[VOICE_FRAME];
    size_t fill;                   /* bytes of frame filled so far */
} voice_t;

int  voice_init(voice_t *v, const char *server, int port);
void voice_close(voice_t *v);

/* Mic on and off. */
int  voice_start(voice_t *v);
void voice_stop(voice_t *v);
bool voice_mic_on(const voice_t *v);
int  voice_mic_fd(const voice_t *v);

/* Send an empty packet so the server learns (or remembers) our address. */
void voice_register(voice_t *v);

/* Called by the event loop when the mic pipe or the UDP socket has data. */
void voice_on_mic_data(voice_t *v);
void voice_on_udp_packet(voice_t *v);

#endif
