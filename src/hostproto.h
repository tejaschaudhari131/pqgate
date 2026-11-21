/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_HOSTPROTO_H
#define PQGATE_HOSTPROTO_H

/*
 * POSIX Unix-socket protocol used by the host fallback for /dev/pqgate.
 *
 *   magic[4]     "PQG1"
 *   flags        uint32le  (bit 0 = token present)
 *   [token_len   uint32le
 *    token       token_len bytes]     if flags & PQGATE_HOST_F_TOKEN
 *   bundle_len   uint32le
 *   bundle       bundle_len bytes
 *
 * Response:
 *   status       uint32le  (pqgate_status_t)
 *
 * The optional auth token is a host stand-in for a QNX secpol channel
 * connect check. It is not a security boundary on a shared machine.
 */

#include "pqgate/status.h"

#include <stddef.h>
#include <stdint.h>

#define PQGATE_HOST_MAGIC "PQG1"
#define PQGATE_HOST_MAGIC_LEN 4
#define PQGATE_HOST_F_TOKEN 1u
#define PQGATE_HOST_MAX_TOKEN 256u

pqgate_status_t pqgate_host_send(int fd, const uint8_t *bundle, size_t bundle_len,
                                 const uint8_t *token, size_t token_len);

/* Server-side: read one request from a connected client.
 * *bundle is malloc'd on success of the read (even if auth later fails);
 * caller frees it. If the token is required and missing/wrong, returns
 * PQGATE_ERR_DENIED and *bundle is NULL.
 */
pqgate_status_t pqgate_host_recv(int fd,
                                 const uint8_t *expected_token, size_t expected_len,
                                 uint8_t **bundle, size_t *bundle_len);

int pqgate_host_connect(const char *socket_path);

pqgate_status_t pqgate_host_reply(int fd, pqgate_status_t st);

#endif
