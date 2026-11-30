#include "protocol.h"

#include <stdio.h>
#include <string.h>

static const char *const TYPE_NAMES[] = { "HELLO", "CHAT", "PING", "ALERT", "SYSTEM" };
#define TYPE_COUNT (sizeof TYPE_NAMES / sizeof TYPE_NAMES[0])

const char *msg_type_name(msg_type_t t)
{
    if ((size_t)t < TYPE_COUNT)
        return TYPE_NAMES[t];
    return "INVALID";
}

static msg_type_t type_from_name(const char *s, size_t len)
{
    for (size_t i = 0; i < TYPE_COUNT; i++) {
        if (strlen(TYPE_NAMES[i]) == len && memcmp(TYPE_NAMES[i], s, len) == 0)
            return (msg_type_t)i;
    }
    return MSG_INVALID;
}

/* Copy n bytes of src into dst and always end with NUL, cutting if needed. */
static void copy_field(char *dst, size_t dst_len, const char *src, size_t n)
{
    if (n >= dst_len)
        n = dst_len - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void msg_init(msg_t *m, msg_type_t type, const char *sender, const char *payload)
{
    if (payload == NULL)
        payload = "";
    m->type = type;
    copy_field(m->sender, sizeof m->sender, sender, strlen(sender));
    copy_field(m->payload, sizeof m->payload, payload, strlen(payload));

    /* A '|' in the sender would shift the fields when decoding. */
    for (char *p = m->sender; *p; p++) {
        if (*p == '|')
            *p = '_';
    }
}

int msg_encode(const msg_t *m, char *buf, size_t len)
{
    int n = snprintf(buf, len, "%s|%s|%s",
                     msg_type_name(m->type), m->sender, m->payload);
    if (n < 0 || (size_t)n >= len)
        return -1;
    return n;
}

int msg_decode(const char *buf, msg_t *m)
{
    const char *bar1 = strchr(buf, '|');
    if (bar1 == NULL)
        return -1;
    const char *bar2 = strchr(bar1 + 1, '|');
    if (bar2 == NULL)
        return -1;

    m->type = type_from_name(buf, (size_t)(bar1 - buf));
    if (m->type == MSG_INVALID)
        return -1;

    copy_field(m->sender, sizeof m->sender, bar1 + 1, (size_t)(bar2 - bar1 - 1));
    copy_field(m->payload, sizeof m->payload, bar2 + 1, strlen(bar2 + 1));
    return 0;
}
