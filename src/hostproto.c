/* SPDX-License-Identifier: Apache-2.0 */
#include "hostproto.h"

#include "pqgate/bundle.h"

#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int read_full(int fd, void *buf, size_t n)
{
    uint8_t *p = buf;
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, p + off, n - off);
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (r == 0) {
            return -1;
        }
        off += (size_t)r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, p + off, n - off);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        off += (size_t)w;
    }
    return 0;
}

static uint32_t load_le32(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static void store_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int tokens_equal(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen)
{
    /* Length is not secret; compare the bytes in a data-independent
     * way when the lengths already match. */
    size_t i;
    uint8_t acc;
    if (alen != blen) {
        return 0;
    }
    acc = 0;
    for (i = 0; i < alen; i++) {
        acc |= (uint8_t)(a[i] ^ b[i]);
    }
    return acc == 0;
}

int pqgate_host_connect(const char *socket_path)
{
    int fd;
    struct sockaddr_un addr;

    if (socket_path == NULL || socket_path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(socket_path) >= sizeof(addr.sun_path)) {
        close(fd);
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(addr.sun_path, socket_path, strlen(socket_path) + 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    return fd;
}

pqgate_status_t pqgate_host_reply(int fd, pqgate_status_t st)
{
    uint8_t b[4];
    store_le32(b, (uint32_t)st);
    if (write_full(fd, b, 4) != 0) {
        return PQGATE_ERR_IO;
    }
    return PQGATE_OK;
}

pqgate_status_t pqgate_host_send(int fd, const uint8_t *bundle, size_t bundle_len,
                                 const uint8_t *token, size_t token_len)
{
    uint8_t hdr[4 + 4];
    uint8_t tmp[4];
    uint32_t flags = 0;
    uint8_t rbuf[4];
    uint32_t rst;

    if (fd < 0 || bundle == NULL || bundle_len == 0) {
        return PQGATE_ERR_USAGE;
    }
    if (bundle_len > (size_t)PQGATE_MAX_PAYLOAD + PQGATE_HEADER_LEN + PQGATE_SIG_LEN) {
        return PQGATE_ERR_FORMAT;
    }
    if (token_len > 0) {
        if (token == NULL || token_len > PQGATE_HOST_MAX_TOKEN) {
            return PQGATE_ERR_USAGE;
        }
        flags |= PQGATE_HOST_F_TOKEN;
    }

    memcpy(hdr, PQGATE_HOST_MAGIC, PQGATE_HOST_MAGIC_LEN);
    store_le32(hdr + 4, flags);
    if (write_full(fd, hdr, sizeof(hdr)) != 0) {
        return PQGATE_ERR_IO;
    }
    if (flags & PQGATE_HOST_F_TOKEN) {
        store_le32(tmp, (uint32_t)token_len);
        if (write_full(fd, tmp, 4) != 0 || write_full(fd, token, token_len) != 0) {
            return PQGATE_ERR_IO;
        }
    }
    store_le32(tmp, (uint32_t)bundle_len);
    if (write_full(fd, tmp, 4) != 0 || write_full(fd, bundle, bundle_len) != 0) {
        return PQGATE_ERR_IO;
    }
    if (read_full(fd, rbuf, 4) != 0) {
        return PQGATE_ERR_IO;
    }
    rst = load_le32(rbuf);
    return (pqgate_status_t)rst;
}

pqgate_status_t pqgate_host_recv(int fd,
                                 const uint8_t *expected_token, size_t expected_len,
                                 uint8_t **bundle, size_t *bundle_len)
{
    uint8_t hdr[8];
    uint32_t flags, tlen, blen;
    uint8_t token[PQGATE_HOST_MAX_TOKEN];
    uint8_t *buf;
    int require = (expected_token != NULL && expected_len > 0);

    if (bundle == NULL || bundle_len == NULL) {
        return PQGATE_ERR_USAGE;
    }
    *bundle = NULL;
    *bundle_len = 0;

    if (read_full(fd, hdr, sizeof(hdr)) != 0) {
        return PQGATE_ERR_IO;
    }
    if (memcmp(hdr, PQGATE_HOST_MAGIC, PQGATE_HOST_MAGIC_LEN) != 0) {
        return PQGATE_ERR_FORMAT;
    }
    flags = load_le32(hdr + 4);
    tlen = 0;
    if (flags & PQGATE_HOST_F_TOKEN) {
        uint8_t tmp[4];
        if (read_full(fd, tmp, 4) != 0) {
            return PQGATE_ERR_IO;
        }
        tlen = load_le32(tmp);
        if (tlen == 0 || tlen > PQGATE_HOST_MAX_TOKEN) {
            return PQGATE_ERR_DENIED;
        }
        if (read_full(fd, token, tlen) != 0) {
            return PQGATE_ERR_IO;
        }
    }

    /* Always drain the bundle so a denied client can read the
     * status reply instead of dying on SIGPIPE. */
    {
        uint8_t tmp[4];
        if (read_full(fd, tmp, 4) != 0) {
            return PQGATE_ERR_IO;
        }
        blen = load_le32(tmp);
    }
    if (blen == 0 || blen > (uint32_t)PQGATE_MAX_PAYLOAD + PQGATE_HEADER_LEN + PQGATE_SIG_LEN) {
        return PQGATE_ERR_FORMAT;
    }
    buf = malloc(blen);
    if (buf == NULL) {
        return PQGATE_ERR_NOMEM;
    }
    if (read_full(fd, buf, blen) != 0) {
        free(buf);
        return PQGATE_ERR_IO;
    }

    if (require) {
        if (!(flags & PQGATE_HOST_F_TOKEN) ||
            !tokens_equal(token, tlen, expected_token, expected_len)) {
            free(buf);
            return PQGATE_ERR_DENIED;
        }
    }

    *bundle = buf;
    *bundle_len = blen;
    return PQGATE_OK;
}
