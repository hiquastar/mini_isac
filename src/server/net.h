#ifndef ISAC_NET_H
#define ISAC_NET_H

/* Server side of the chat channel: a ZeroMQ ROUTER socket.
 * ROUTER puts an identity frame in front of every message, so the server
 * knows which client sent it and can answer that client only. */

#include <stdbool.h>
#include <czmq.h>

#include "protocol.h"

#define NET_IDENTITY_LEN 256
#define NET_IP_LEN       64

typedef struct {
    zsock_t *router;
} net_t;

/* One received message plus where it came from. */
typedef struct {
    unsigned char identity[NET_IDENTITY_LEN];
    size_t identity_len;
    char ip[NET_IP_LEN];   /* sender IP, used to match its UDP voice packets */
    msg_t msg;
} net_in_t;

int  net_init(net_t *n, int port);
void net_close(net_t *n);

/* Raw socket handle for zmq_poll(). */
void *net_socket(net_t *n);

/* True while there are messages waiting. zmq_poll() wakes once, so the
 * caller reads until this returns false. */
bool net_has_message(net_t *n);

/* Read one message. Returns 0, or -1 if the message was not valid. */
int net_recv(net_t *n, net_in_t *in);

int net_send_to(net_t *n, const unsigned char *identity, size_t identity_len,
                const msg_t *m);

#endif
