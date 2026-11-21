/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Mock ECU: a stand-in for a vehicle / device control process.
 *
 * It periodically "runs" a control loop and, when a verified payload
 * appears at --applied (published by pqgate after a successful check),
 * it loads the new "firmware" image. The process never verifies
 * signatures itself — that is the gate's job. Under a QNX security
 * policy the ECU is typed ecu_t and may connect to /dev/pqgate, but
 * it is not an updater.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef __QNX__
#include <fcntl.h>
#include <unistd.h>
#endif

static void usage(const char *argv0)
{
    fprintf(stderr,
            "Usage: %s [--applied PATH] [--loops N] [--interval-ms N]\n"
            "\n"
            "  --applied PATH    File published by pqgate (default applied.bin)\n"
            "  --loops N         Control-loop iterations (0 = forever)\n"
            "  --interval-ms N   Delay between loop ticks (default 200)\n",
            argv0);
}

static void sleep_ms(unsigned ms)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000);
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {
        /* retry remaining time */
    }
}

static int load_applied(const char *path, off_t *size, time_t *mtime)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        return -1;
    }
    *size = st.st_size;
    *mtime = st.st_mtime;
    return 0;
}

int main(int argc, char **argv)
{
    const char *applied = "applied.bin";
    unsigned loops = 25;
    unsigned interval_ms = 200;
    int forever = 0;
    unsigned i;
    int have_image = 0;
    off_t last_size = 0;
    time_t last_mtime = 0;
    int iarg;

    for (iarg = 1; iarg < argc; iarg++) {
        if ((strcmp(argv[iarg], "--applied") == 0
             || strcmp(argv[iarg], "--loops") == 0
             || strcmp(argv[iarg], "--interval-ms") == 0)
            && iarg + 1 >= argc) {
            fprintf(stderr, "mock_ecu: missing argument for %s\n", argv[iarg]);
            return 2;
        }
        if (strcmp(argv[iarg], "--applied") == 0) {
            applied = argv[++iarg];
        } else if (strcmp(argv[iarg], "--loops") == 0) {
            loops = (unsigned)strtoul(argv[++iarg], NULL, 10);
            forever = (loops == 0);
        } else if (strcmp(argv[iarg], "--interval-ms") == 0) {
            interval_ms = (unsigned)strtoul(argv[++iarg], NULL, 10);
        } else if (strcmp(argv[iarg], "-h") == 0 || strcmp(argv[iarg], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "mock_ecu: unknown argument: %s\n", argv[iarg]);
            usage(argv[0]);
            return 2;
        }
    }

    fprintf(stdout, "mock_ecu: control loop starting (watching %s)\n", applied);
    fflush(stdout);

    for (i = 0; forever || i < loops; i++) {
        off_t size = 0;
        time_t mtime = 0;
        if (load_applied(applied, &size, &mtime) == 0) {
            if (!have_image || mtime != last_mtime || size != last_size) {
                fprintf(stdout,
                        "mock_ecu: accepted firmware published (%ld bytes) — applying\n",
                        (long)size);
                fflush(stdout);
                have_image = 1;
                last_size = size;
                last_mtime = mtime;
            }
        }
        fprintf(stdout, "mock_ecu: tick %u safety loop running%s\n",
                i + 1, have_image ? " (image loaded)" : " (waiting for first image)");
        fflush(stdout);
        sleep_ms(interval_ms);
    }

    fprintf(stdout, "mock_ecu: loop ended cleanly\n");
    return 0;
}
