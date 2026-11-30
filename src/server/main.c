/* isac_server: chat relay, voice relay and RSSI motion sensing.
 * One event loop, no threads. zmq_poll() waits on the ROUTER socket. */

#include <stdio.h>
#include <string.h>

#include "log.h"
#include "net.h"
#include "protocol.h"
#include "version.h"

#define TICK_SECONDS 0.2

static void usage(void)
{
    printf("usage: isac_server [--version]\n");
}

static int parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            print_version("isac_server");
            return 1;
        }
        usage();
        return strcmp(argv[i], "--help") == 0 ? 1 : -1;
    }
    return 0;
}

/* Milestone 2: send every CHAT straight back to the client that sent it. */
static void handle_message(net_t *net, const net_in_t *in)
{
    const msg_t *m = &in->msg;

    if (m->type == MSG_CHAT) {
        log_info("[%s] %s", m->sender, m->payload);
        msg_t echo;
        msg_init(&echo, MSG_CHAT, m->sender, m->payload);
        net_send_to(net, in->identity, in->identity_len, &echo);
    } else if (m->type == MSG_HELLO) {
        log_info("%s says hello from %s", m->sender, in->ip);
    }
}

int main(int argc, char **argv)
{
    int rc = parse_args(argc, argv);
    if (rc != 0)
        return rc > 0 ? 0 : 1;

    net_t net;
    if (net_init(&net, ISAC_CHAT_PORT) != 0)
        return 1;

    print_version("isac_server");
    log_info("chat on TCP port %d", ISAC_CHAT_PORT);

    zmq_pollitem_t items[1];
    memset(items, 0, sizeof items);
    items[0].socket = net_socket(&net);
    items[0].events = ZMQ_POLLIN;

    /* CZMQ sets zsys_interrupted when Ctrl+C is pressed. */
    while (!zsys_interrupted) {
        if (zmq_poll(items, 1, (long)(TICK_SECONDS * 1000)) < 0)
            continue;   /* interrupted by a signal, loop checks the flag */

        while (net_has_message(&net)) {
            net_in_t in;
            if (net_recv(&net, &in) == 0)
                handle_message(&net, &in);
        }
    }

    log_info("shutting down");
    net_close(&net);
    return 0;
}
