#include "chat.h"

#include <string.h>

#include "log.h"

int chat_connect(chat_t *c, const char *server, const char *name, const char *mac)
{
    snprintf(c->name, sizeof c->name, "%s", name);
    snprintf(c->mac, sizeof c->mac, "%s", mac);

    c->dealer = zsock_new(ZMQ_DEALER);
    if (c->dealer == NULL)
        return -1;

    /* A fixed identity means the server still knows us after a reconnect.
     * Name plus MAC keeps it unique per person and machine. */
    char identity[ISAC_NAME_LEN + CHAT_MAC_LEN + 2];
    snprintf(identity, sizeof identity, "%s@%s", c->name, c->mac);
    zsock_set_identity(c->dealer, identity);

    /* Send timeout 0: a full queue drops the message instead of freezing
     * the event loop. Linger 0: do not wait for unsent messages on exit. */
    zsock_set_sndtimeo(c->dealer, 0);
    zsock_set_linger(c->dealer, 0);
    zsock_set_sndhwm(c->dealer, 100);

    if (zsock_connect(c->dealer, "tcp://%s:%d", server, ISAC_CHAT_PORT) != 0) {
        log_error("could not connect to %s:%d", server, ISAC_CHAT_PORT);
        zsock_destroy(&c->dealer);
        return -1;
    }
    return chat_hello(c);
}

void chat_close(chat_t *c)
{
    zsock_destroy(&c->dealer);
}

int chat_hello(chat_t *c)
{
    char payload[ISAC_NAME_LEN + CHAT_MAC_LEN + 2];
    snprintf(payload, sizeof payload, "%s,%s", c->name, c->mac);
    return chat_send(c, MSG_HELLO, payload);
}

int chat_send(chat_t *c, msg_type_t type, const char *payload)
{
    msg_t m;
    char buf[ISAC_MSG_LEN];

    msg_init(&m, type, c->name, payload);
    if (msg_encode(&m, buf, sizeof buf) < 0)
        return -1;
    return zstr_send(c->dealer, buf);
}

void *chat_socket(chat_t *c)
{
    return zsock_resolve(c->dealer);
}

bool chat_has_message(chat_t *c)
{
    return (zsock_events(c->dealer) & ZMQ_POLLIN) != 0;
}

int chat_recv(chat_t *c, msg_t *out)
{
    char *text = zstr_recv(c->dealer);
    if (text == NULL)
        return -1;
    int rc = msg_decode(text, out);
    zstr_free(&text);
    return rc;
}
