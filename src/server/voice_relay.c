#include "voice_relay.h"

#include <arpa/inet.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "log.h"

#define PACKET_MAX 2048

int voice_relay_init(voice_relay_t *v, int port)
{
    struct sockaddr_in addr;

    v->fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (v->fd < 0) {
        log_error("UDP socket: %s", strerror(errno));
        return -1;
    }

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);
    if (bind(v->fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        log_error("could not use UDP port %d: %s", port, strerror(errno));
        close(v->fd);
        v->fd = -1;
        return -1;
    }
    return 0;
}

void voice_relay_close(voice_relay_t *v)
{
    if (v->fd >= 0)
        close(v->fd);
    v->fd = -1;
}

static bool same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b)
{
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

void voice_relay_handle(voice_relay_t *v, state_t *s)
{
    unsigned char buf[PACKET_MAX];
    struct sockaddr_in from;
    socklen_t from_len = sizeof from;

    ssize_t n = recvfrom(v->fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &from_len);
    if (n < 0)
        return;

    /* A UDP packet carries no name. We find the client by its IP, which we
     * know from its TCP chat connection. */
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
    client_t *sender = state_find_by_ip(s, ip);
    if (sender == NULL)
        return;   /* not joined yet, the client sends again every second */

    if (!sender->has_udp || !same_addr(&sender->udp_addr, &from)) {
        sender->udp_addr = from;
        sender->has_udp = true;
        log_info("%s voice address %s:%d", sender->name, ip, ntohs(from.sin_port));
    }
    if (n == 0)
        return;   /* empty packet: only registers the address */

    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &s->clients[i];
        if (c->in_use && c != sender && c->has_udp)
            sendto(v->fd, buf, (size_t)n, 0, (struct sockaddr *)&c->udp_addr, sizeof c->udp_addr);
    }
}
