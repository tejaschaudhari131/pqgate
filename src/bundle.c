/* SPDX-License-Identifier: Apache-2.0 */
#include "pqgate/bundle.h"

#include "api.h"
#include "fips202.h"

#include <stdlib.h>
#include <string.h>

static uint32_t load_le32(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static void store_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int mem_is_zero(const uint8_t *p, size_t n)
{
    uint8_t acc = 0;
    size_t i;
    for (i = 0; i < n; i++) {
        acc |= p[i];
    }
    return acc == 0;
}

const char *pqgate_status_str(pqgate_status_t st)
{
    switch (st) {
    case PQGATE_OK:            return "ok";
    case PQGATE_ERR_FORMAT:    return "malformed bundle";
    case PQGATE_ERR_UNSUPPORTED: return "unsupported bundle version";
    case PQGATE_ERR_SIGNATURE: return "signature verification failed";
    case PQGATE_ERR_UNKNOWN_KEY: return "unknown key id";
    case PQGATE_ERR_WRONG_KEY: return "key id does not match public key";
    case PQGATE_ERR_ROLLBACK:  return "rollback counter rejected";
    case PQGATE_ERR_IO:        return "i/o error";
    case PQGATE_ERR_CRYPTO:    return "crypto operation failed";
    case PQGATE_ERR_NOMEM:     return "out of memory";
    case PQGATE_ERR_USAGE:     return "invalid argument";
    case PQGATE_ERR_DENIED:    return "access denied";
    default:                   return "unknown error";
    }
}

pqgate_status_t pqgate_keygen(uint8_t pk[PQGATE_PK_LEN], uint8_t sk[PQGATE_SK_LEN])
{
    if (pk == NULL || sk == NULL) {
        return PQGATE_ERR_USAGE;
    }
    if (PQCLEAN_MLDSA65_CLEAN_CRYPTO_PUBLICKEYBYTES != PQGATE_PK_LEN ||
        PQCLEAN_MLDSA65_CLEAN_CRYPTO_SECRETKEYBYTES != PQGATE_SK_LEN ||
        PQCLEAN_MLDSA65_CLEAN_CRYPTO_BYTES != PQGATE_SIG_LEN) {
        return PQGATE_ERR_CRYPTO;
    }
    if (PQCLEAN_MLDSA65_CLEAN_crypto_sign_keypair(pk, sk) != 0) {
        return PQGATE_ERR_CRYPTO;
    }
    return PQGATE_OK;
}

void pqgate_key_id_from_pk(const uint8_t pk[PQGATE_PK_LEN],
                           uint8_t id[PQGATE_KEY_ID_LEN])
{
    shake256(id, PQGATE_KEY_ID_LEN, pk, PQGATE_PK_LEN);
}

pqgate_status_t pqgate_bundle_parse(const uint8_t *buf, size_t len,
                                    pqgate_bundle_view_t *view)
{
    uint32_t payload_len;
    size_t total;

    if (buf == NULL || view == NULL) {
        return PQGATE_ERR_USAGE;
    }
    memset(view, 0, sizeof(*view));
    if (len < (size_t)PQGATE_HEADER_LEN + (size_t)PQGATE_SIG_LEN) {
        return PQGATE_ERR_FORMAT;
    }
    if (memcmp(buf, PQGATE_MAGIC, 7) != 0 || buf[7] != '\0') {
        return PQGATE_ERR_FORMAT;
    }

    view->version = load_le32(buf + 8);
    view->flags = load_le32(buf + 12);
    view->rollback_counter = load_le32(buf + 16);
    payload_len = load_le32(buf + 20);
    memcpy(view->key_id, buf + 24, PQGATE_KEY_ID_LEN);

    if (view->version != PQGATE_VERSION) {
        return PQGATE_ERR_UNSUPPORTED;
    }
    if (view->flags != 0) {
        return PQGATE_ERR_UNSUPPORTED;
    }
    if (!mem_is_zero(buf + 40, 16)) {
        return PQGATE_ERR_FORMAT;
    }
    if (payload_len == 0 || payload_len > PQGATE_MAX_PAYLOAD) {
        return PQGATE_ERR_FORMAT;
    }

    total = (size_t)PQGATE_HEADER_LEN + (size_t)payload_len + (size_t)PQGATE_SIG_LEN;
    if (len != total) {
        return PQGATE_ERR_FORMAT;
    }

    view->payload_len = payload_len;
    view->payload = buf + PQGATE_HEADER_LEN;
    view->sig = buf + PQGATE_HEADER_LEN + payload_len;
    view->sig_len = PQGATE_SIG_LEN;
    return PQGATE_OK;
}

pqgate_status_t pqgate_bundle_sign(const uint8_t *payload, size_t payload_len,
                                   uint32_t rollback_counter,
                                   const uint8_t pk[PQGATE_PK_LEN],
                                   const uint8_t sk[PQGATE_SK_LEN],
                                   uint8_t **out, size_t *out_len)
{
    uint8_t *buf;
    size_t total;
    size_t siglen = PQGATE_SIG_LEN;
    uint8_t key_id[PQGATE_KEY_ID_LEN];

    if (payload == NULL || pk == NULL || sk == NULL || out == NULL || out_len == NULL) {
        return PQGATE_ERR_USAGE;
    }
    if (payload_len == 0 || payload_len > PQGATE_MAX_PAYLOAD) {
        return PQGATE_ERR_USAGE;
    }

    pqgate_key_id_from_pk(pk, key_id);
    total = (size_t)PQGATE_HEADER_LEN + payload_len + (size_t)PQGATE_SIG_LEN;
    buf = (uint8_t *)calloc(1, total);
    if (buf == NULL) {
        return PQGATE_ERR_NOMEM;
    }

    memcpy(buf, PQGATE_MAGIC, 7);
    buf[7] = '\0';
    store_le32(buf + 8, PQGATE_VERSION);
    store_le32(buf + 12, 0);
    store_le32(buf + 16, rollback_counter);
    store_le32(buf + 20, (uint32_t)payload_len);
    memcpy(buf + 24, key_id, PQGATE_KEY_ID_LEN);
    memcpy(buf + PQGATE_HEADER_LEN, payload, payload_len);

    if (PQCLEAN_MLDSA65_CLEAN_crypto_sign_signature(buf + PQGATE_HEADER_LEN + payload_len,
                                                    &siglen,
                                                    buf,
                                                    (size_t)PQGATE_HEADER_LEN + payload_len,
                                                    sk) != 0
        || siglen != PQGATE_SIG_LEN) {
        free(buf);
        return PQGATE_ERR_CRYPTO;
    }

    *out = buf;
    *out_len = total;
    return PQGATE_OK;
}

pqgate_status_t pqgate_bundle_verify(const uint8_t *buf, size_t len,
                                     const uint8_t pk[PQGATE_PK_LEN],
                                     uint32_t last_counter,
                                     uint32_t *new_counter,
                                     const uint8_t **payload, size_t *payload_len)
{
    pqgate_bundle_view_t view;
    pqgate_status_t st;
    uint8_t expected_id[PQGATE_KEY_ID_LEN];
    size_t signed_len;

    if (pk == NULL) {
        return PQGATE_ERR_USAGE;
    }
    st = pqgate_bundle_parse(buf, len, &view);
    if (st != PQGATE_OK) {
        return st;
    }

    pqgate_key_id_from_pk(pk, expected_id);
    if (memcmp(view.key_id, expected_id, PQGATE_KEY_ID_LEN) != 0) {
        return PQGATE_ERR_WRONG_KEY;
    }

    /* Cryptographic check before the rollback policy so a tampered
     * replay is reported as a signature failure, not a stale counter. */
    signed_len = (size_t)PQGATE_HEADER_LEN + (size_t)view.payload_len;
    if (PQCLEAN_MLDSA65_CLEAN_crypto_sign_verify(view.sig, view.sig_len,
                                                 buf, signed_len, pk) != 0) {
        return PQGATE_ERR_SIGNATURE;
    }

    if (view.rollback_counter <= last_counter) {
        return PQGATE_ERR_ROLLBACK;
    }

    if (new_counter != NULL) {
        *new_counter = view.rollback_counter;
    }
    if (payload != NULL) {
        *payload = view.payload;
    }
    if (payload_len != NULL) {
        *payload_len = view.payload_len;
    }
    return PQGATE_OK;
}
