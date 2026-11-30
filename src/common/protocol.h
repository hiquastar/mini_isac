#ifndef ISAC_PROTOCOL_H
#define ISAC_PROTOCOL_H

/* Message format for the TCP (ZeroMQ) channel.
 * Every message is one text frame: TYPE|SENDER|PAYLOAD
 * Example: CHAT|Danny|hello everyone */

#include <stddef.h>

#define ISAC_CHAT_PORT   5555
#define ISAC_VOICE_PORT  5556

#define ISAC_NAME_LEN    32
#define ISAC_PAYLOAD_LEN 512
#define ISAC_MSG_LEN     (16 + ISAC_NAME_LEN + ISAC_PAYLOAD_LEN)

/* SYSTEM payload the server sends when it gets a message from a client it
 * does not know (for example after a timeout). The client answers with a
 * new HELLO. */
#define ISAC_REJOIN "rejoin"

typedef enum {
    MSG_HELLO,   /* client -> server, payload "name,mac" */
    MSG_CHAT,    /* client -> server -> other clients, payload is the text */
    MSG_PING,    /* client -> server, empty payload, 5 times per second */
    MSG_ALERT,   /* server -> clients, motion alert text */
    MSG_SYSTEM,  /* server -> clients, join / leave / info text */
    MSG_INVALID
} msg_type_t;

typedef struct {
    msg_type_t type;
    char sender[ISAC_NAME_LEN];
    char payload[ISAC_PAYLOAD_LEN];
} msg_t;

/* Fill a message. Too long fields are cut. payload may be NULL. */
void msg_init(msg_t *m, msg_type_t type, const char *sender, const char *payload);

/* Write m into buf as "TYPE|SENDER|PAYLOAD". Returns the length, or -1 if
 * buf is too small. */
int msg_encode(const msg_t *m, char *buf, size_t len);

/* Parse a NUL terminated string into m. Returns 0, or -1 if it is not a
 * valid message. The payload may itself contain '|'. */
int msg_decode(const char *buf, msg_t *m);

const char *msg_type_name(msg_type_t t);

#endif
