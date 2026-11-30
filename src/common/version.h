#ifndef ISAC_VERSION_H
#define ISAC_VERSION_H

#include <stdio.h>
#include <czmq.h>

/* meson.build sets ISAC_VERSION. This fallback only matters if someone
 * compiles a file by hand without Meson. */
#ifndef ISAC_VERSION
#define ISAC_VERSION "unknown"
#endif

/* Print the program name, our version and the CZMQ / ZeroMQ versions.
 * Asking the libraries for their version at run time also proves that
 * the program really links against them. */
static inline void print_version(const char *program)
{
    int cz_major, cz_minor, cz_patch;
    int zmq_major, zmq_minor, zmq_patch;

    zsys_version(&cz_major, &cz_minor, &cz_patch);
    zmq_version(&zmq_major, &zmq_minor, &zmq_patch);

    printf("%s %s (CZMQ %d.%d.%d, ZeroMQ %d.%d.%d)\n",
           program, ISAC_VERSION,
           cz_major, cz_minor, cz_patch,
           zmq_major, zmq_minor, zmq_patch);
}

#endif
