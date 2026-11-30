/* isac_client: text chat and voice over the same WiFi link.
 * One event loop, no threads. zmq_poll() waits on stdin and the DEALER
 * socket together. */

#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "chat.h"
#include "log.h"
#include "protocol.h"
#include "version.h"
#include "voice.h"

#define TICK_SECONDS  0.2   /* PING rate: 5 per second keeps RSSI fresh */
#define REJOIN_PAUSE  2.0   /* at most one new HELLO per 2 seconds */
#define REGISTER_EVERY 1.0  /* send our UDP address to the server this often */
#define LINE_LEN      ISAC_PAYLOAD_LEN

typedef struct {
    const char *server;
    const char *name;
    const char *iface;
} options_t;

typedef struct {
    chat_t chat;
    voice_t voice;
    bool running;
    char line[LINE_LEN];   /* typed text that has no newline yet */
    size_t line_len;
    double last_hello;
} client_app_t;

static void usage(void)
{
    printf("usage: isac_client --name NAME [--server IP] [--iface IFACE] [--version]\n"
           "  --name    your name in the chat\n"
           "  --server  server address (default 127.0.0.1)\n"
           "  --iface   WiFi interface, used to read your MAC address\n");
}

/* Returns 0 to run, 1 to exit with success, -1 on bad arguments. */
static int parse_args(int argc, char **argv, options_t *opt)
{
    opt->server = "127.0.0.1";
    opt->name = NULL;
    opt->iface = NULL;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(arg, "--version") == 0) {
            print_version("isac_client");
            return 1;
        } else if (strcmp(arg, "--help") == 0) {
            usage();
            return 1;
        } else if (strcmp(arg, "--server") == 0 && next) {
            opt->server = next;
            i++;
        } else if (strcmp(arg, "--name") == 0 && next) {
            opt->name = next;
            i++;
        } else if (strcmp(arg, "--iface") == 0 && next) {
            opt->iface = next;
            i++;
        } else {
            usage();
            return -1;
        }
    }
    if (opt->name == NULL || opt->name[0] == '\0') {
        usage();
        return -1;
    }
    return 0;
}

/* Interface names go into a shell command on macOS, so allow only safe
 * characters. */
static bool iface_name_ok(const char *s)
{
    if (s == NULL || *s == '\0' || strlen(s) > 15)
        return false;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-' && *s != '.')
            return false;
    }
    return true;
}

#ifdef __APPLE__
static const char *default_iface(void)
{
    return "en0";   /* WiFi on most Macs */
}

/* macOS: the "ether" line of ifconfig holds the MAC. */
static bool read_mac(const char *iface, char *mac, size_t len)
{
    char cmd[64];
    char line[256];
    bool found = false;

    snprintf(cmd, sizeof cmd, "ifconfig %s 2>/dev/null", iface);
    FILE *p = popen(cmd, "r");
    if (p == NULL)
        return false;
    while (!found && fgets(line, sizeof line, p)) {
        char value[32];
        if (sscanf(line, " ether %31s", value) == 1) {
            snprintf(mac, len, "%s", value);
            found = true;
        }
    }
    pclose(p);
    return found;
}
#else
/* Linux: the first interface with a "wireless" folder is the WiFi card. */
static const char *default_iface(void)
{
    static char name[64];
    DIR *dir = opendir("/sys/class/net");
    struct dirent *e;

    if (dir == NULL)
        return NULL;
    while ((e = readdir(dir)) != NULL) {
        char path[320];
        struct stat st;
        snprintf(path, sizeof path, "/sys/class/net/%s/wireless", e->d_name);
        if (e->d_name[0] != '.' && stat(path, &st) == 0) {
            snprintf(name, sizeof name, "%.63s", e->d_name);
            closedir(dir);
            return name;
        }
    }
    closedir(dir);
    return NULL;
}

static bool read_mac(const char *iface, char *mac, size_t len)
{
    char path[128];
    char value[32];

    snprintf(path, sizeof path, "/sys/class/net/%s/address", iface);
    FILE *fp = fopen(path, "r");
    if (fp == NULL)
        return false;
    bool ok = fscanf(fp, "%31s", value) == 1;
    fclose(fp);
    if (ok)
        snprintf(mac, len, "%s", value);
    return ok;
}
#endif

/* The server matches RSSI readings to clients by MAC, so it must be the
 * address this machine really uses on the WiFi network. */
static void find_mac(const char *iface, char *mac, size_t len)
{
    snprintf(mac, len, "00:00:00:00:00:00");
    if (iface == NULL)
        iface = default_iface();
    if (!iface_name_ok(iface) || !read_mac(iface, mac, len)) {
        log_warn("no WiFi MAC found, motion sensing will not see this client");
        return;
    }
    for (char *p = mac; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    log_info("WiFi interface %s, MAC %s", iface, mac);
}

static void on_sigpipe(int sig)
{
    (void)sig;
}

static void show_message(const msg_t *m)
{
    switch (m->type) {
    case MSG_CHAT:
        printf("[%s] %s\n", m->sender, m->payload);
        break;
    case MSG_ALERT:
        printf("!! %s\n", m->payload);
        break;
    case MSG_SYSTEM:
        printf("* %s\n", m->payload);
        break;
    default:
        break;
    }
    fflush(stdout);
}

static void handle_line(client_app_t *app, char *line)
{
    size_t n = strlen(line);
    if (n > 0 && line[n - 1] == '\r')
        line[n - 1] = '\0';
    if (line[0] == '\0')
        return;

    if (strcmp(line, "/quit") == 0) {
        app->running = false;
    } else if (strcmp(line, "/talk") == 0) {
        if (voice_mic_on(&app->voice)) {
            voice_stop(&app->voice);
            printf("* mic off\n");
        } else if (voice_start(&app->voice) == 0) {
            printf("* mic on, type /talk again to stop (use headphones)\n");
        }
        fflush(stdout);
    } else {
        chat_send(&app->chat, MSG_CHAT, line);
    }
}

/* Read what is waiting on stdin and handle every complete line. We use
 * read() and our own buffer, because stdio buffering would hide lines
 * from zmq_poll(). */
static void on_stdin(client_app_t *app)
{
    char buf[256];
    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
    if (n <= 0) {
        app->running = false;   /* Ctrl+D or closed input */
        return;
    }
    for (ssize_t i = 0; i < n; i++) {
        if (buf[i] == '\n') {
            app->line[app->line_len] = '\0';
            handle_line(app, app->line);
            app->line_len = 0;
        } else if (app->line_len < sizeof app->line - 1) {
            app->line[app->line_len++] = buf[i];
        }
    }
}

static void on_chat(client_app_t *app)
{
    while (chat_has_message(&app->chat)) {
        msg_t m;
        if (chat_recv(&app->chat, &m) != 0)
            continue;

        if (m.type == MSG_SYSTEM && strcmp(m.payload, ISAC_REJOIN) == 0) {
            /* The server forgot us (timeout or restart). Say hello again. */
            double now = time_now();
            if (now - app->last_hello >= REJOIN_PAUSE) {
                app->last_hello = now;
                chat_hello(&app->chat);
            }
            continue;
        }
        show_message(&m);
    }
}

int main(int argc, char **argv)
{
    options_t opt;
    int rc = parse_args(argc, argv, &opt);
    if (rc != 0)
        return rc > 0 ? 0 : 1;

    char mac[CHAT_MAC_LEN];
    find_mac(opt.iface, mac, sizeof mac);

    client_app_t app;
    memset(&app, 0, sizeof app);
    app.running = true;

    /* If play dies, writing to its pipe raises SIGPIPE, which would kill
     * us. An empty handler turns it into a normal write error. Not SIG_IGN:
     * that would be passed on to rec and play, and then rec would not stop
     * when we close its pipe. A handler is reset in child processes. */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigpipe;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPIPE, &sa, NULL);

    if (chat_connect(&app.chat, opt.server, opt.name, mac) != 0)
        return 1;
    if (voice_init(&app.voice, opt.server, ISAC_VOICE_PORT) != 0) {
        chat_close(&app.chat);
        return 1;
    }
    app.last_hello = time_now();
    log_info("connected to %s as %s. Type a message, /talk or /quit", opt.server, opt.name);

    double next_ping = time_now();
    double next_register = time_now() + REGISTER_EVERY;

    while (app.running && !zsys_interrupted) {
        /* stdin, chat socket and UDP socket always; the mic pipe only
         * while the mic is on. */
        zmq_pollitem_t items[4];
        memset(items, 0, sizeof items);
        items[0].fd = STDIN_FILENO;
        items[0].events = ZMQ_POLLIN;
        items[1].socket = chat_socket(&app.chat);
        items[1].events = ZMQ_POLLIN;
        items[2].fd = app.voice.fd;
        items[2].events = ZMQ_POLLIN;
        items[3].fd = voice_mic_fd(&app.voice);
        items[3].events = ZMQ_POLLIN;
        int count = voice_mic_on(&app.voice) ? 4 : 3;

        double wait = next_ping - time_now();
        long wait_ms = wait > 0 ? (long)(wait * 1000) : 0;

        if (zmq_poll(items, count, wait_ms) < 0)
            continue;
        if (items[0].revents & ZMQ_POLLIN)
            on_stdin(&app);
        if (items[1].revents & ZMQ_POLLIN)
            on_chat(&app);
        if (items[2].revents & ZMQ_POLLIN)
            voice_on_udp_packet(&app.voice);
        if (count == 4 && (items[3].revents & ZMQ_POLLIN))
            voice_on_mic_data(&app.voice);

        /* PING is the heartbeat, and it keeps WiFi traffic flowing so the
         * server gets fresh RSSI values. */
        double now = time_now();
        if (now >= next_ping) {
            chat_send(&app.chat, MSG_PING, NULL);
            next_ping = now + TICK_SECONDS;
        }
        /* Remind the server of our UDP address, in case it restarted or
         * got our first packet before our HELLO. */
        if (now >= next_register) {
            voice_register(&app.voice);
            next_register = now + REGISTER_EVERY;
        }
    }

    voice_close(&app.voice);
    chat_close(&app.chat);
    return 0;
}
