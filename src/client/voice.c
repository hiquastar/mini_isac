#include "voice.h"

#include <errno.h>
#include <netdb.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "log.h"

#define REC_CMD  "rec -q -t raw -r 8000 -b 16 -c 1 -e signed -"
#define PLAY_CMD "play -q -t raw -r 8000 -b 16 -c 1 -e signed -"

int voice_init(voice_t *v, const char *server, int port)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;

    memset(v, 0, sizeof *v);
    v->fd = -1;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(server, NULL, &hints, &res) != 0 || res == NULL) {
        log_error("could not resolve %s", server);
        return -1;
    }
    memcpy(&v->server, res->ai_addr, sizeof v->server);
    v->server.sin_port = htons((unsigned short)port);
    freeaddrinfo(res);

    /* No bind(): the system picks a free port, and the server learns it
     * from our first packet. */
    v->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (v->fd < 0) {
        log_error("UDP socket: %s", strerror(errno));
        return -1;
    }
    voice_register(v);
    return 0;
}

void voice_close(voice_t *v)
{
    voice_stop(v);
    if (v->play != NULL)
        pclose(v->play);
    v->play = NULL;
    if (v->fd >= 0)
        close(v->fd);
    v->fd = -1;
}

void voice_register(voice_t *v)
{
    sendto(v->fd, "", 0, 0, (struct sockaddr *)&v->server, sizeof v->server);
}

int voice_start(voice_t *v)
{
    if (v->rec != NULL)
        return 0;
    v->rec = popen(REC_CMD, "r");
    if (v->rec == NULL) {
        log_warn("could not start rec: %s", strerror(errno));
        return -1;
    }
    v->fill = 0;
    voice_register(v);
    return 0;
}

void voice_stop(voice_t *v)
{
    if (v->rec == NULL)
        return;
    /* Closing the pipe makes rec exit on its next write. */
    pclose(v->rec);
    v->rec = NULL;
    v->fill = 0;
}

bool voice_mic_on(const voice_t *v)
{
    return v->rec != NULL;
}

int voice_mic_fd(const voice_t *v)
{
    return v->rec != NULL ? fileno(v->rec) : -1;
}

void voice_on_mic_data(voice_t *v)
{
    /* read() may return less than a full frame, so collect bytes until we
     * have 320, then send them as one packet. */
    ssize_t n = read(fileno(v->rec), v->frame + v->fill, VOICE_FRAME - v->fill);
    if (n <= 0) {
        log_warn("microphone stopped. Is SoX installed and a mic connected?");
        voice_stop(v);
        return;
    }
    v->fill += (size_t)n;
    if (v->fill == VOICE_FRAME) {
        sendto(v->fd, v->frame, VOICE_FRAME, 0, (struct sockaddr *)&v->server, sizeof v->server);
        v->fill = 0;
    }
}

void voice_on_udp_packet(voice_t *v)
{
    unsigned char buf[2048];
    ssize_t n = recv(v->fd, buf, sizeof buf, 0);
    if (n <= 0 || v->play_broken)
        return;

    if (v->play == NULL) {
        v->play = popen(PLAY_CMD, "w");
        if (v->play == NULL) {
            v->play_broken = true;
            return;
        }
    }
    /* write() on the raw fd, so stdio does not hold the audio back. */
    if (write(fileno(v->play), buf, (size_t)n) != n) {
        log_warn("speaker playback failed. Is SoX installed?");
        pclose(v->play);
        v->play = NULL;
        v->play_broken = true;
    }
}
