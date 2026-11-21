/* SPDX-License-Identifier: Apache-2.0 */
#include "pqgate/bundle.h"
#include "trust.h"
#include "hostproto.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static void usage(const char *argv0)
{
    fprintf(stderr,
            "pqsign — host signing CLI for PQGate ML-DSA-65 bundles\n"
            "\n"
            "Usage:\n"
            "  %s keygen --pk FILE --sk FILE\n"
            "  %s sign   --sk FILE --pk FILE --counter N --in PAYLOAD --out BUNDLE\n"
            "  %s verify --pk FILE --counter-was N --in BUNDLE\n"
            "  %s submit --in BUNDLE [--socket PATH] [--auth-token FILE]\n"
            "\n"
            "`sign` needs the matching public key so the bundle can carry the\n"
            "correct key_id (SHAKE256(pk)[:16]). `verify` is a host-side check;\n"
            "it does not update on-target rollback state (use pqgate --check).\n"
            "`submit` talks to the pqgate host daemon over a Unix socket\n"
            "(stand-in for writing to /dev/pqgate). Omit --auth-token to\n"
            "exercise the unauthorized-client path.\n",
            argv0, argv0, argv0, argv0);
}

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long sz;
    if (f == NULL) {
        fprintf(stderr, "pqsign: cannot open %s\n", path);
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = malloc((size_t)sz);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *len = (size_t)sz;
    return buf;
}

static int write_file(const char *path, const uint8_t *buf, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "pqsign: cannot write %s\n", path);
        return -1;
    }
    if (fwrite(buf, 1, len, f) != len) {
        fclose(f);
        fprintf(stderr, "pqsign: short write to %s\n", path);
        return -1;
    }
    if (fclose(f) != 0) {
        return -1;
    }
    return 0;
}

static int cmd_keygen(const char *pk_path, const char *sk_path)
{
    uint8_t pk[PQGATE_PK_LEN];
    uint8_t sk[PQGATE_SK_LEN];
    uint8_t id[PQGATE_KEY_ID_LEN];
    pqgate_status_t st;
    size_t i;

    if (pk_path == NULL || sk_path == NULL) {
        fprintf(stderr, "pqsign keygen: --pk and --sk are required\n");
        return 2;
    }
    st = pqgate_keygen(pk, sk);
    if (st != PQGATE_OK) {
        fprintf(stderr, "pqsign: keygen failed: %s\n", pqgate_status_str(st));
        return 1;
    }
    if (write_file(pk_path, pk, PQGATE_PK_LEN) != 0) {
        return 1;
    }
    if (write_file(sk_path, sk, PQGATE_SK_LEN) != 0) {
        return 1;
    }
    pqgate_key_id_from_pk(pk, id);
    fprintf(stdout, "algorithm: %s\nkey_id: ", PQGATE_ALGNAME);
    for (i = 0; i < PQGATE_KEY_ID_LEN; i++) {
        fprintf(stdout, "%02x", id[i]);
    }
    fprintf(stdout, "\npk: %s\nsk: %s\n", pk_path, sk_path);
    return 0;
}

static int cmd_sign(const char *pk_path, const char *sk_path,
                    const char *in_path, const char *out_path,
                    uint32_t counter)
{
    uint8_t pk[PQGATE_PK_LEN];
    uint8_t sk[PQGATE_SK_LEN];
    uint8_t *payload = NULL;
    uint8_t *bundle = NULL;
    size_t payload_len = 0, bundle_len = 0;
    pqgate_status_t st;
    int rc = 1;

    if (pk_path == NULL || sk_path == NULL || in_path == NULL || out_path == NULL) {
        fprintf(stderr, "pqsign sign: --pk --sk --in --out are required\n");
        return 2;
    }
    if (pqgate_trust_load_pk(pk_path, pk) != PQGATE_OK) {
        fprintf(stderr, "pqsign: cannot load public key %s\n", pk_path);
        return 1;
    }
    {
        size_t sk_len = 0;
        uint8_t *skbuf = read_file(sk_path, &sk_len);
        if (skbuf == NULL || sk_len != PQGATE_SK_LEN) {
            fprintf(stderr, "pqsign: secret key %s is not %u bytes\n",
                    sk_path, (unsigned)PQGATE_SK_LEN);
            free(skbuf);
            return 1;
        }
        memcpy(sk, skbuf, PQGATE_SK_LEN);
        free(skbuf);
    }
    payload = read_file(in_path, &payload_len);
    if (payload == NULL) {
        return 1;
    }
    st = pqgate_bundle_sign(payload, payload_len, counter, pk, sk, &bundle, &bundle_len);
    if (st != PQGATE_OK) {
        fprintf(stderr, "pqsign: sign failed: %s\n", pqgate_status_str(st));
        goto done;
    }
    if (write_file(out_path, bundle, bundle_len) != 0) {
        goto done;
    }
    fprintf(stdout, "wrote %s (%zu bytes, counter %u)\n", out_path, bundle_len, counter);
    rc = 0;
done:
    free(payload);
    free(bundle);
    return rc;
}

static int cmd_verify(const char *pk_path, const char *in_path, uint32_t last)
{
    uint8_t pk[PQGATE_PK_LEN];
    uint8_t *bundle = NULL;
    size_t len = 0;
    uint32_t next = 0;
    const uint8_t *payload = NULL;
    size_t payload_len = 0;
    pqgate_status_t st;

    if (pk_path == NULL || in_path == NULL) {
        fprintf(stderr, "pqsign verify: --pk and --in are required\n");
        return 2;
    }
    if (pqgate_trust_load_pk(pk_path, pk) != PQGATE_OK) {
        fprintf(stderr, "pqsign: cannot load public key %s\n", pk_path);
        return 1;
    }
    bundle = read_file(in_path, &len);
    if (bundle == NULL) {
        return 1;
    }
    st = pqgate_bundle_verify(bundle, len, pk, last, &next, &payload, &payload_len);
    free(bundle);
    if (st != PQGATE_OK) {
        fprintf(stderr, "rejected: %s\n", pqgate_status_str(st));
        return 1;
    }
    fprintf(stdout, "accepted (counter %u, payload %zu bytes)\n", next, payload_len);
    return 0;
}


static uint8_t *load_token(const char *path, size_t *len)
{
    uint8_t *tok = read_file(path, len);
    if (tok == NULL) {
        return NULL;
    }
    if (*len > 0 && tok[*len - 1] == '\n') {
        (*len)--;
    }
    return tok;
}

static int cmd_submit(const char *in_path, const char *socket_path, const char *token_path)
{
    uint8_t *bundle = NULL;
    size_t bundle_len = 0;
    uint8_t *token = NULL;
    size_t token_len = 0;
    const char *sock = (socket_path != NULL) ? socket_path : "/tmp/pqgate.sock";
    int fd;
    pqgate_status_t st;
    int rc = 1;

    if (in_path == NULL) {
        fprintf(stderr, "pqsign submit: --in is required\n");
        return 2;
    }
    bundle = read_file(in_path, &bundle_len);
    if (bundle == NULL) {
        return 1;
    }
    if (token_path != NULL) {
        token = load_token(token_path, &token_len);
        if (token == NULL) {
            free(bundle);
            return 1;
        }
    }

    /* If the server closes early, a write must not kill the process. */
    (void)signal(SIGPIPE, SIG_IGN);
    fd = pqgate_host_connect(sock);
    if (fd < 0) {
        fprintf(stderr, "pqsign submit: connect %s: %s\n", sock, strerror(errno));
        free(bundle);
        free(token);
        return 1;
    }
    st = pqgate_host_send(fd, bundle, bundle_len, token, token_len);
    close(fd);
    if (st != PQGATE_OK) {
        fprintf(stderr, "rejected: %s\n", pqgate_status_str(st));
        goto done;
    }
    fprintf(stdout, "accepted\n");
    rc = 0;
done:
    free(bundle);
    free(token);
    return rc;
}

int main(int argc, char **argv)
{
    const char *cmd;
    const char *pk = NULL, *sk = NULL, *in = NULL, *out = NULL;
    const char *socket_path = NULL, *token_path = NULL;
    int have_counter = 0;
    uint32_t counter = 0;
    int i;

    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }
    cmd = argv[1];
    if (strcmp(cmd, "-h") == 0 || strcmp(cmd, "--help") == 0) {
        usage(argv[0]);
        return 0;
    }

    for (i = 2; i < argc; i++) {
        if ((strcmp(argv[i], "--pk") == 0 || strcmp(argv[i], "--sk") == 0
             || strcmp(argv[i], "--in") == 0 || strcmp(argv[i], "--out") == 0
             || strcmp(argv[i], "--counter") == 0
             || strcmp(argv[i], "--counter-was") == 0
             || strcmp(argv[i], "--socket") == 0
             || strcmp(argv[i], "--auth-token") == 0)
            && i + 1 >= argc) {
            fprintf(stderr, "pqsign: missing argument for %s\n", argv[i]);
            return 2;
        }
        if (strcmp(argv[i], "--pk") == 0) {
            pk = argv[++i];
        } else if (strcmp(argv[i], "--sk") == 0) {
            sk = argv[++i];
        } else if (strcmp(argv[i], "--in") == 0) {
            in = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0) {
            out = argv[++i];
        } else if (strcmp(argv[i], "--socket") == 0) {
            socket_path = argv[++i];
        } else if (strcmp(argv[i], "--auth-token") == 0) {
            token_path = argv[++i];
        } else if (strcmp(argv[i], "--counter") == 0
                   || strcmp(argv[i], "--counter-was") == 0) {
            char *end = NULL;
            unsigned long v = strtoul(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0') {
                fprintf(stderr, "pqsign: invalid counter\n");
                return 2;
            }
            counter = (uint32_t)v;
            have_counter = 1;
        } else {
            fprintf(stderr, "pqsign: unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (strcmp(cmd, "keygen") == 0) {
        return cmd_keygen(pk, sk);
    }
    if (strcmp(cmd, "sign") == 0) {
        if (!have_counter) {
            fprintf(stderr, "pqsign sign: --counter is required\n");
            return 2;
        }
        return cmd_sign(pk, sk, in, out, counter);
    }
    if (strcmp(cmd, "verify") == 0) {
        return cmd_verify(pk, in, have_counter ? counter : 0);
    }
    if (strcmp(cmd, "submit") == 0) {
        return cmd_submit(in, socket_path, token_path);
    }

    fprintf(stderr, "pqsign: unknown command: %s\n", cmd);
    usage(argv[0]);
    return 2;
}
