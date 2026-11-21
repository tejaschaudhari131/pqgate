/* SPDX-License-Identifier: Apache-2.0 */
#include "pqgate/bundle.h"
#include "state.h"
#include "trust.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failed = 0;
static int g_passed = 0;

#define EXPECT(cond, msg)                                                      \
    do {                                                                       \
        if (cond) {                                                            \
            printf("  PASS  %s\n", (msg));                                     \
            g_passed++;                                                        \
        } else {                                                               \
            printf("  FAIL  %s\n", (msg));                                     \
            g_failed++;                                                        \
        }                                                                      \
    } while (0)

#define EXPECT_ST(st, want, msg)                                               \
    do {                                                                       \
        if ((st) == (want)) {                                                  \
            printf("  PASS  %s\n", (msg));                                     \
            g_passed++;                                                        \
        } else {                                                               \
            printf("  FAIL  %s (got %s, want %s)\n", (msg),                    \
                   pqgate_status_str(st), pqgate_status_str(want));            \
            g_failed++;                                                        \
        }                                                                      \
    } while (0)

static void rm_rf_dir(const char *dir)
{
    /* Test dirs only contain a handful of small files we created. */
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    (void)system(cmd);
}

static int write_file(const char *path, const uint8_t *buf, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    if (fwrite(buf, 1, len, f) != len) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

int main(void)
{
    uint8_t pk[PQGATE_PK_LEN];
    uint8_t sk[PQGATE_SK_LEN];
    uint8_t pk2[PQGATE_PK_LEN];
    uint8_t sk2[PQGATE_SK_LEN];
    const uint8_t payload[] = "ecu-firmware-v2: brake-map-rev7";
    const size_t payload_len = sizeof(payload) - 1;
    uint8_t *bundle = NULL;
    size_t bundle_len = 0;
    uint8_t *tampered = NULL;
    uint8_t *wrong_key = NULL;
    size_t wrong_len = 0;
    uint32_t next = 0;
    const uint8_t *out_p = NULL;
    size_t out_len = 0;
    pqgate_status_t st;
    char tmpdir[] = "/tmp/pqgate-test-XXXXXX";
    char trust_dir[1024], state_dir[1024], pk_path[1024];
    uint32_t last = 0;
    uint8_t found_pk[PQGATE_PK_LEN];
    uint8_t key_id[PQGATE_KEY_ID_LEN];

    printf("PQGate host tests (ML-DSA-65 sign / verify / policy)\n");

    /* --- keygen + valid sign/verify --- */
    st = pqgate_keygen(pk, sk);
    EXPECT_ST(st, PQGATE_OK, "keygen (key A)");
    st = pqgate_keygen(pk2, sk2);
    EXPECT_ST(st, PQGATE_OK, "keygen (key B)");
    EXPECT(memcmp(pk, pk2, PQGATE_PK_LEN) != 0, "keygen produced distinct public keys");

    st = pqgate_bundle_sign(payload, payload_len, 1, pk, sk, &bundle, &bundle_len);
    EXPECT_ST(st, PQGATE_OK, "sign bundle (counter 1)");
    EXPECT(bundle != NULL && bundle_len == PQGATE_HEADER_LEN + payload_len + PQGATE_SIG_LEN,
           "bundle length is header + payload + ML-DSA-65 signature");

    st = pqgate_bundle_verify(bundle, bundle_len, pk, 0, &next, &out_p, &out_len);
    EXPECT_ST(st, PQGATE_OK, "valid update is accepted");
    EXPECT(next == 1, "accepted counter is 1");
    EXPECT(out_len == payload_len && memcmp(out_p, payload, payload_len) == 0,
           "accepted payload matches input");

    /* --- tamper: flip a payload byte, signature must fail --- */
    tampered = malloc(bundle_len);
    EXPECT(tampered != NULL, "allocate tampered copy");
    if (tampered != NULL) {
        memcpy(tampered, bundle, bundle_len);
        tampered[PQGATE_HEADER_LEN] ^= 0x01;
        st = pqgate_bundle_verify(tampered, bundle_len, pk, 0, &next, NULL, NULL);
        EXPECT_ST(st, PQGATE_ERR_SIGNATURE, "tampered payload is rejected");
        /* Flip a signature byte instead. */
        memcpy(tampered, bundle, bundle_len);
        tampered[bundle_len - 1] ^= 0x80;
        st = pqgate_bundle_verify(tampered, bundle_len, pk, 0, &next, NULL, NULL);
        EXPECT_ST(st, PQGATE_ERR_SIGNATURE, "tampered signature is rejected");
        free(tampered);
    }

    /* --- signed header fields (version, counter, key_id) are bound --- */
    if (bundle != NULL) {
        uint8_t *mut = malloc(bundle_len);
        EXPECT(mut != NULL, "allocate header-mutation copy");
        if (mut != NULL) {
            memcpy(mut, bundle, bundle_len);
            mut[8] ^= 0x01; /* version */
            st = pqgate_bundle_verify(mut, bundle_len, pk, 0, &next, NULL, NULL);
            /* Parse rejects an unknown version before the signature check.
             * The signed region is still bytes [0, 56+N), which includes
             * version; see the counter flip below for a crypto binding proof. */
            EXPECT_ST(st, PQGATE_ERR_UNSUPPORTED, "tampered version is rejected at parse");
            memcpy(mut, bundle, bundle_len);
            mut[16] ^= 0x02; /* rollback_counter */
            st = pqgate_bundle_verify(mut, bundle_len, pk, 0, &next, NULL, NULL);
            EXPECT_ST(st, PQGATE_ERR_SIGNATURE, "tampered counter is rejected");
            memcpy(mut, bundle, bundle_len);
            mut[24] ^= 0x04; /* key_id */
            st = pqgate_bundle_verify(mut, bundle_len, pk, 0, &next, NULL, NULL);
            /* key_id no longer matches pk, reported as wrong key before or
             * after the signature check depending on order. Either is a reject. */
            EXPECT(st == PQGATE_ERR_WRONG_KEY || st == PQGATE_ERR_SIGNATURE,
                   "tampered key_id is rejected");
            free(mut);
        }
    }

    /* --- unsigned / truncated --- */
    st = pqgate_bundle_verify(bundle, PQGATE_HEADER_LEN + payload_len, pk, 0, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_FORMAT, "unsigned / truncated bundle is rejected");
    st = pqgate_bundle_verify((const uint8_t *)"not-a-bundle", 12, pk, 0, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_FORMAT, "garbage input is rejected");

    /* --- rollback --- */
    st = pqgate_bundle_verify(bundle, bundle_len, pk, 1, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_ROLLBACK, "equal counter is rejected (anti-rollback)");
    st = pqgate_bundle_verify(bundle, bundle_len, pk, 5, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_ROLLBACK, "lower counter is rejected (anti-rollback)");

    /* --- wrong key --- */
    st = pqgate_bundle_verify(bundle, bundle_len, pk2, 0, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_WRONG_KEY, "bundle signed by key A is rejected under key B");

    st = pqgate_bundle_sign(payload, payload_len, 1, pk2, sk2, &wrong_key, &wrong_len);
    EXPECT_ST(st, PQGATE_OK, "sign a second bundle with key B");
    st = pqgate_bundle_verify(wrong_key, wrong_len, pk, 0, &next, NULL, NULL);
    EXPECT_ST(st, PQGATE_ERR_WRONG_KEY, "key-B bundle is rejected under key A");

    /* --- trust store + persisted rollback state --- */
    if (mkdtemp(tmpdir) == NULL) {
        printf("  FAIL  mkdtemp: %s\n", strerror(errno));
        g_failed++;
    } else {
        snprintf(trust_dir, sizeof(trust_dir), "%s/trust", tmpdir);
        snprintf(state_dir, sizeof(state_dir), "%s/state", tmpdir);
        snprintf(pk_path, sizeof(pk_path), "%s/root.pk", trust_dir);
        if (mkdir(trust_dir, 0700) != 0) {
            printf("  FAIL  mkdir trust: %s\n", strerror(errno));
            g_failed++;
        } else {
            EXPECT(write_file(pk_path, pk, PQGATE_PK_LEN) == 0, "write trusted public key");
            pqgate_key_id_from_pk(pk, key_id);
            st = pqgate_trust_find(trust_dir, key_id, found_pk);
            EXPECT_ST(st, PQGATE_OK, "trust store finds key A");
            EXPECT(memcmp(found_pk, pk, PQGATE_PK_LEN) == 0, "trust store returns the same pk");

            pqgate_key_id_from_pk(pk2, key_id);
            st = pqgate_trust_find(trust_dir, key_id, found_pk);
            EXPECT_ST(st, PQGATE_ERR_UNKNOWN_KEY, "trust store rejects unknown key id");

            st = pqgate_state_load(state_dir, key_id, &last);
            /* key_id is key B's; either way a missing file is counter 0 */
            pqgate_key_id_from_pk(pk, key_id);
            st = pqgate_state_load(state_dir, key_id, &last);
            EXPECT_ST(st, PQGATE_OK, "state load on empty dir (counter 0)");
            EXPECT(last == 0, "initial rollback counter is 0");

            st = pqgate_bundle_verify(bundle, bundle_len, pk, last, &next, NULL, NULL);
            EXPECT_ST(st, PQGATE_OK, "first update accepted against persisted state");
            st = pqgate_state_store(state_dir, key_id, next);
            EXPECT_ST(st, PQGATE_OK, "persist accepted counter 1");

            st = pqgate_state_load(state_dir, key_id, &last);
            EXPECT_ST(st, PQGATE_OK, "reload persisted counter");
            EXPECT(last == 1, "persisted counter is 1");
            st = pqgate_bundle_verify(bundle, bundle_len, pk, last, &next, NULL, NULL);
            EXPECT_ST(st, PQGATE_ERR_ROLLBACK, "replaying the same bundle is rejected");

            /* A later counter with the same key is accepted. */
            {
                uint8_t *v2 = NULL;
                size_t v2_len = 0;
                const uint8_t payload2[] = "ecu-firmware-v3";
                st = pqgate_bundle_sign(payload2, sizeof(payload2) - 1, 2, pk, sk, &v2, &v2_len);
                EXPECT_ST(st, PQGATE_OK, "sign bundle (counter 2)");
                st = pqgate_bundle_verify(v2, v2_len, pk, last, &next, NULL, NULL);
                EXPECT_ST(st, PQGATE_OK, "later counter is accepted");
                free(v2);
            }
        }
        rm_rf_dir(tmpdir);
    }

    free(bundle);
    free(wrong_key);

    printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
