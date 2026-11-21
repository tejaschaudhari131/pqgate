/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_RESMGR_H
#define PQGATE_RESMGR_H

#include "pqgate/status.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *device;      /* QNX: /dev/pqgate */
    const char *applied_device; /* QNX: /dev/pqgate-applied (optional) */
    const char *socket_path; /* POSIX host fallback */
    const char *trust_dir;
    const char *state_dir;
    const char *applied_path;
    /* Host-only stand-in for a secpol connect allow: if token_len > 0,
     * clients must present this token. Unused on QNX (policy does it). */
    const uint8_t *auth_token;
    size_t auth_token_len;
} pqgate_server_cfg_t;

/* Verify one in-memory bundle against the trust store and rollback
 * state, and on success write the payload to applied_path (if set)
 * and advance the counter. Shared by the QNX resmgr and the host
 * socket / --check paths.
 */
pqgate_status_t pqgate_accept_bundle(const pqgate_server_cfg_t *cfg,
                                     const uint8_t *bundle, size_t len);

/* Run the long-lived server: QNX resource manager when compiled
 * with __QNX__, otherwise a POSIX Unix-domain socket.
 */
int pqgate_run_server(const pqgate_server_cfg_t *cfg);

#endif
