/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_BUNDLE_H
#define PQGATE_BUNDLE_H

#include "pqgate/status.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PQGate update bundle v1
 *
 *  offset  size  field
 *  0       8     magic "PQGATE1\0"
 *  8       4     version (uint32le, currently 1)
 *  12      4     flags (uint32le, must be 0 in v1)
 *  16      4     rollback_counter (uint32le)
 *  20      4     payload_len (uint32le)
 *  24      16    key_id (SHAKE256(pk)[:16])
 *  40      16    reserved (must be zero)
 *  56      N     payload
 *  56+N    3309  ML-DSA-65 signature over bytes [0, 56+N)
 *
 * All multi-byte integers are little-endian. The signature is FIPS 204
 * ML-DSA-65 with an empty context string.
 */

#define PQGATE_MAGIC "PQGATE1"
#define PQGATE_MAGIC_LEN 8
#define PQGATE_VERSION 1u
#define PQGATE_HEADER_LEN 56u
#define PQGATE_KEY_ID_LEN 16u
#define PQGATE_SIG_LEN 3309u
#define PQGATE_PK_LEN 1952u
#define PQGATE_SK_LEN 4032u
#define PQGATE_MAX_PAYLOAD (16u * 1024u * 1024u)

#define PQGATE_ALGNAME "ML-DSA-65"

typedef struct {
    uint32_t version;
    uint32_t flags;
    uint32_t rollback_counter;
    uint32_t payload_len;
    uint8_t key_id[PQGATE_KEY_ID_LEN];
    const uint8_t *payload; /* points into the caller's buffer, not owned */
    const uint8_t *sig;     /* points into the caller's buffer, not owned */
    size_t sig_len;
} pqgate_bundle_view_t;

pqgate_status_t pqgate_keygen(uint8_t pk[PQGATE_PK_LEN], uint8_t sk[PQGATE_SK_LEN]);

/* key_id = SHAKE256(pk)[:16] */
void pqgate_key_id_from_pk(const uint8_t pk[PQGATE_PK_LEN],
                           uint8_t id[PQGATE_KEY_ID_LEN]);

/* Allocate *out (caller frees) and write a signed bundle. */
pqgate_status_t pqgate_bundle_sign(const uint8_t *payload, size_t payload_len,
                                   uint32_t rollback_counter,
                                   const uint8_t pk[PQGATE_PK_LEN],
                                   const uint8_t sk[PQGATE_SK_LEN],
                                   uint8_t **out, size_t *out_len);

/* Parse without cryptographic checks. The view aliases `buf`. */
pqgate_status_t pqgate_bundle_parse(const uint8_t *buf, size_t len,
                                    pqgate_bundle_view_t *view);

/* Verify signature under `pk` (key_id must match) and enforce
 * rollback_counter > last_counter. On success, *payload / *payload_len
 * alias the input buffer and *new_counter is the accepted counter.
 */
pqgate_status_t pqgate_bundle_verify(const uint8_t *buf, size_t len,
                                     const uint8_t pk[PQGATE_PK_LEN],
                                     uint32_t last_counter,
                                     uint32_t *new_counter,
                                     const uint8_t **payload, size_t *payload_len);

#ifdef __cplusplus
}
#endif

#endif
