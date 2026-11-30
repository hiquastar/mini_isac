#ifndef ISAC_LOG_H
#define ISAC_LOG_H

/* Terminal logging, timers and CSV files. */

#include <stdio.h>

#if defined(__GNUC__) || defined(__clang__)
#define ISAC_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define ISAC_PRINTF(fmt, args)
#endif

/* Seconds from a steady clock. Use it for timers, it never jumps. */
double time_now(void);

/* Seconds since 1970. Use it for timestamps in log files. */
double time_wall(void);

/* Print one line with the time and a level in front. */
void log_info(const char *fmt, ...) ISAC_PRINTF(1, 2);
void log_warn(const char *fmt, ...) ISAC_PRINTF(1, 2);
void log_error(const char *fmt, ...) ISAC_PRINTF(1, 2);

/* Open a CSV file for appending. Creates the folder if needed and writes
 * the header line when the file is new. Returns NULL on failure. */
FILE *csv_open(const char *path, const char *header);

#endif
