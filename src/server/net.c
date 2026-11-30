#include "net.h"

#include <string.h>

#include "log.h"

int net_init(net_t *n, int port)
{
    n->router = zsock_new(ZMQ_ROUTER);
    if (n->router == NULL)
        return -1;

    /* A client that reconnects with the same identity takes over its old
     * connection instead of being refused. */
    zsock_set_router_handover(n->router, 1);
    zsock_set_linger(n->router, 0);

    if (zsock_bind(n->router, "tcp://*:%d", port) < 0) {
        log_error("could not listen on TCP port %d", port);
        zsock_destroy(&n->router);
        return -1;
    }
    return 0;
}

void net_close(net_t *n)
{
    zsock_destroy(&n->router);
}

void *net_socket(net_t *n)
{
    return zsock_resolve(n->router);
}

bool net_has_message(net_t *n)
{
    return (zsock_events(n->router) & ZMQ_POLLIN) != 0;
}

int net_recv(net_t *n, net_in_t *in)
{
    zmsg_t *zm = zmsg_recv(n->router);
    if (zm == NULL)
        return -1;

    int rc = -1;
    /* DEALER clients send one frame, ROUTER adds the identity in front. */
    if (zmsg_size(zm) == 2) {
        zframe_t *id = zmsg_first(zm);
        zframe_t *body = zmsg_next(zm);
        size_t id_len = zframe_size(id);

        if (id_len > 0 && id_len <= sizeof in->identity) {
            memcpy(in->identity, zframe_data(id), id_len);
            in->identity_len = id_len;

            /* libzmq tells us the TCP peer address of the sender. */
            const char *peer = zframe_meta(body, "Peer-Address");
            snprintf(in->ip, sizeof in->ip, "%s", peer ? peer : "");

            char *text = zframe_strdup(body);
            if (text != NULL) {
                rc = msg_decode(text, &in->msg);
                free(text);
            }
        }
    }
    zmsg_destroy(&zm);
    return rc;
}

int net_send_to(net_t *n, const unsigned char *identity, size_t identity_len,
                const msg_t *m)
{
    char buf[ISAC_MSG_LEN];
    if (msg_encode(m, buf, sizeof buf) < 0)
        return -1;

    /* ROUTER reads the first frame as the address and drops it on send. */
    zmsg_t *zm = zmsg_new();
    zmsg_addmem(zm, identity, identity_len);
    zmsg_addstr(zm, buf);
    return zmsg_send(&zm, n->router);
}

void net_broadcast(net_t *n, const state_t *s, const msg_t *m, const client_t *except)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        const client_t *c = &s->clients[i];
        if (c->in_use && c != except)
            net_send_to(n, c->identity, c->identity_len, m);
    }
}
