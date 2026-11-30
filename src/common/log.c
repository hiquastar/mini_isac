#include "log.h"

#include <errno.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static double clock_seconds(clockid_t id)
{
    struct timespec ts;
    clock_gettime(id, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

double time_now(void)
{
    return clock_seconds(CLOCK_MONOTONIC);
}

double time_wall(void)
{
    return clock_seconds(CLOCK_REALTIME);
}

static void log_line(FILE *out, const char *level, const char *fmt, va_list ap)
{
    time_t t = time(NULL);
    struct tm tm;
    char stamp[16];

    localtime_r(&t, &tm);
    strftime(stamp, sizeof stamp, "%H:%M:%S", &tm);

    fprintf(out, "%s %-5s ", stamp, level);
    vfprintf(out, fmt, ap);
    fputc('\n', out);
    fflush(out);
}

void log_info(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    log_line(stdout, "INFO", fmt, ap);
    va_end(ap);
}

void log_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    log_line(stderr, "WARN", fmt, ap);
    va_end(ap);
}

void log_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    log_line(stderr, "ERROR", fmt, ap);
    va_end(ap);
}

/* Create the folder part of path, for example "logs" in "logs/rssi.csv". */
static void make_parent_dir(const char *path)
{
    const char *slash = strrchr(path, '/');
    char dir[256];

    if (slash == NULL || (size_t)(slash - path) >= sizeof dir)
        return;
    memcpy(dir, path, (size_t)(slash - path));
    dir[slash - path] = '\0';

    if (mkdir(dir, 0755) != 0 && errno != EEXIST)
        log_warn("could not create folder %s: %s", dir, strerror(errno));
}

FILE *csv_open(const char *path, const char *header)
{
    make_parent_dir(path);

    FILE *fp = fopen(path, "a");
    if (fp == NULL)
        return NULL;

    /* Only a new, empty file gets the header. */
    fseek(fp, 0, SEEK_END);
    if (ftell(fp) == 0) {
        fprintf(fp, "%s\n", header);
        fflush(fp);
    }
    return fp;
}
