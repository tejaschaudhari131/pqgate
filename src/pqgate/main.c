/* SPDX-License-Identifier: Apache-2.0 */
#include "resmgr.h"

#include "trust.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *argv0)
{
    fprintf(stderr,
            "Usage:\n"
            "  %s [options]                 # run the gate server\n"
            "  %s [options] --check FILE    # verify one bundle and exit\n"
            "\n"
            "Options:\n"
            "  --trust DIR       Directory of trusted ML-DSA-65 public keys (*.pk)\n"
            "  --state DIR       Directory for per-key rollback counters\n"
            "  --applied PATH    Where a successfully verified payload is published\n"
            "  --device PATH     QNX device path (default /dev/pqgate)\n"
            "  --socket PATH     POSIX host socket (default /tmp/pqgate.sock)\n"
            "  --auth-token FILE Host stand-in for secpol: require this token\n"
            "  --check FILE      Verify a single bundle, update state, then exit\n"
            "  -h, --help        Show this help\n"
            "\n"
            "On QNX the server attaches a resource manager. On Linux/macOS it\n"
            "listens on a Unix socket so the same verify path can be tested\n"
            "before the QNX SDP is installed.\n",
            argv0, argv0);
}

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long sz;

    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    sz = ftell(f);
    if (sz < 0) {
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

int main(int argc, char **argv)
{
    pqgate_server_cfg_t cfg;
    const char *check = NULL;
    int i;

    memset(&cfg, 0, sizeof(cfg));
    cfg.device = "/dev/pqgate";
    cfg.applied_device = "/dev/pqgate-applied";
    cfg.socket_path = "/tmp/pqgate.sock";
    cfg.trust_dir = "trust";
    cfg.state_dir = "state";
    cfg.applied_path = "applied.bin";

    for (i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--trust") == 0 || strcmp(argv[i], "--state") == 0
             || strcmp(argv[i], "--applied") == 0 || strcmp(argv[i], "--device") == 0
             || strcmp(argv[i], "--socket") == 0 || strcmp(argv[i], "--check") == 0
             || strcmp(argv[i], "--auth-token") == 0)
            && i + 1 >= argc) {
            fprintf(stderr, "pqgate: missing argument for %s\n", argv[i]);
            free((void *)cfg.auth_token);
            return 2;
        }
        if (strcmp(argv[i], "--trust") == 0) {
            cfg.trust_dir = argv[++i];
        } else if (strcmp(argv[i], "--state") == 0) {
            cfg.state_dir = argv[++i];
        } else if (strcmp(argv[i], "--applied") == 0) {
            cfg.applied_path = argv[++i];
        } else if (strcmp(argv[i], "--device") == 0) {
            cfg.device = argv[++i];
        } else if (strcmp(argv[i], "--socket") == 0) {
            cfg.socket_path = argv[++i];
        } else if (strcmp(argv[i], "--auth-token") == 0) {
            const char *tokpath = argv[++i];
            cfg.auth_token = read_file(tokpath, &cfg.auth_token_len);
            if (cfg.auth_token == NULL) {
                fprintf(stderr, "pqgate: cannot read auth token %s\n", tokpath);
                return 2;
            }
            /* Allow a trailing newline from `echo secret > token`. */
            if (cfg.auth_token_len > 0 &&
                cfg.auth_token[cfg.auth_token_len - 1] == '\n') {
                cfg.auth_token_len--;
            }
            if (cfg.auth_token_len == 0) {
                fprintf(stderr, "pqgate: auth token %s is empty\n", tokpath);
                free((void *)cfg.auth_token);
                cfg.auth_token = NULL;
                return 2;
            }
        } else if (strcmp(argv[i], "--check") == 0) {
            check = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            free((void *)cfg.auth_token);
            return 0;
        } else {
            fprintf(stderr, "pqgate: unknown argument: %s\n", argv[i]);
            usage(argv[0]);
            free((void *)cfg.auth_token);
            return 2;
        }
    }

    if (check != NULL) {
        size_t len = 0;
        uint8_t *buf = read_file(check, &len);
        pqgate_status_t st;
        if (buf == NULL) {
            fprintf(stderr, "pqgate: cannot read %s\n", check);
            free((void *)cfg.auth_token);
            return 1;
        }
        st = pqgate_accept_bundle(&cfg, buf, len);
        free(buf);
        if (st != PQGATE_OK) {
            fprintf(stderr, "pqgate: rejected: %s\n", pqgate_status_str(st));
            free((void *)cfg.auth_token);
            return 1;
        }
        fprintf(stdout, "accepted\n");
        free((void *)cfg.auth_token);
        return 0;
    }

    /* The server loop does not return on success. */
    {
        int rc = pqgate_run_server(&cfg) == 0 ? 0 : 1;
        free((void *)cfg.auth_token);
        return rc;
    }
}
