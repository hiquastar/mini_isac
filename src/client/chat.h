#ifndef ISAC_CHAT_H
#define ISAC_CHAT_H

/* Client side of the chat channel: a ZeroMQ DEALER socket. */

#include <stdbool.h>
#include <czmq.h>

#include "protocol.h"

#define CHAT_MAC_LEN 18

typedef struct {
    zsock_t *dealer;
    char name[ISAC_NAME_LEN];
    char mac[CHAT_MAC_LEN];
} chat_t;

/* Connect to the server and send HELLO with our name and MAC. */
int  chat_connect(chat_t *c, const char *server, const char *name, const char *mac);
void chat_close(chat_t *c);

/* Send HELLO again, for example when the server asks us to rejoin. */
int chat_hello(chat_t *c);

/* Send one message. Never blocks: if the server is away and the queue is
 * full, the message is dropped and -1 is returned. */
int chat_send(chat_t *c, msg_type_t type, const char *payload);

void *chat_socket(chat_t *c);
bool chat_has_message(chat_t *c);
int  chat_recv(chat_t *c, msg_t *out);

#endif
