/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_STATUS_H
#define PQGATE_STATUS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PQGATE_OK = 0,
    PQGATE_ERR_FORMAT = 1,       /* bad magic, truncated, reserved nonzero */
    PQGATE_ERR_UNSUPPORTED = 2,  /* unknown bundle version */
    PQGATE_ERR_SIGNATURE = 3,    /* ML-DSA verify failed (tamper / unsound sig) */
    PQGATE_ERR_UNKNOWN_KEY = 4,  /* key_id is not in the trust store */
    PQGATE_ERR_WRONG_KEY = 5,    /* key_id does not match the supplied public key */
    PQGATE_ERR_ROLLBACK = 6,     /* counter is not strictly greater than last accepted */
    PQGATE_ERR_IO = 7,
    PQGATE_ERR_CRYPTO = 8,
    PQGATE_ERR_NOMEM = 9,
    PQGATE_ERR_USAGE = 10,
    PQGATE_ERR_DENIED = 11  /* unauthorized client (host stand-in for secpol) */
} pqgate_status_t;

const char *pqgate_status_str(pqgate_status_t st);

#ifdef __cplusplus
}
#endif

#endif
