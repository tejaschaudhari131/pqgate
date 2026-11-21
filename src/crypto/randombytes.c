/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Cryptographic randomness for PQClean ML-DSA.
 *
 * Linux: getrandom(2).
 * QNX and other POSIX: /dev/urandom, then /dev/random.
 *
 * QNX 8.0 does not provide getrandom(). Use the QNX random service
 * (/dev/urandom, same as /dev/random). The QSTI for QEMU typically
 * starts this service; if the device is missing, start `random` as
 * documented in qemu/README.md. Do not fall back to libc random().
 */
#define _GNU_SOURCE
#include "randombytes.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/random.h>
#endif

static int read_device(const char *path, uint8_t *out, size_t n)
{
    int fd;
    size_t off = 0;

    do {
        fd = open(path, O_RDONLY);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        return -1;
    }

    while (off < n) {
        ssize_t r = read(fd, out + off, n - off);
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            close(fd);
            return -1;
        }
        if (r == 0) {
            close(fd);
            return -1;
        }
        off += (size_t)r;
    }
    close(fd);
    return 0;
}

int PQCLEAN_randombytes(uint8_t *output, size_t n)
{
    if (n == 0) {
        return 0;
    }
    if (output == NULL) {
        return -1;
    }

#if defined(__linux__) && !defined(__QNX__)
    {
        size_t off = 0;
        while (off < n) {
            ssize_t r = getrandom(output + off, n - off, 0);
            if (r < 0) {
                if (errno == EINTR) {
                    continue;
                }
                /* Fallback if getrandom is unavailable (ancient kernel). */
                break;
            }
            off += (size_t)r;
        }
        if (off == n) {
            return 0;
        }
    }
#endif

    if (read_device("/dev/urandom", output, n) == 0) {
        return 0;
    }
    return read_device("/dev/random", output, n);
}
