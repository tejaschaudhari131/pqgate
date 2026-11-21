/* SPDX-License-Identifier: Apache-2.0 */
#include "trust.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static pqgate_status_t read_exact(const char *path, uint8_t *buf, size_t want)
{
    FILE *f;
    size_t n;
    unsigned char extra;

    f = fopen(path, "rb");
    if (f == NULL) {
        return PQGATE_ERR_IO;
    }
    n = fread(buf, 1, want, f);
    if (n != want) {
        fclose(f);
        return PQGATE_ERR_FORMAT;
    }
    /* Reject files that are not exactly one public key. */
    if (fread(&extra, 1, 1, f) == 1) {
        fclose(f);
        return PQGATE_ERR_FORMAT;
    }
    fclose(f);
    return PQGATE_OK;
}

pqgate_status_t pqgate_trust_load_pk(const char *path, uint8_t pk[PQGATE_PK_LEN])
{
    if (path == NULL || pk == NULL) {
        return PQGATE_ERR_USAGE;
    }
    return read_exact(path, pk, PQGATE_PK_LEN);
}

pqgate_status_t pqgate_trust_find(const char *trust_dir,
                                  const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                  uint8_t pk[PQGATE_PK_LEN])
{
    DIR *d;
    struct dirent *ent;
    pqgate_status_t found = PQGATE_ERR_UNKNOWN_KEY;
    char path[512];

    if (trust_dir == NULL || key_id == NULL || pk == NULL) {
        return PQGATE_ERR_USAGE;
    }

    d = opendir(trust_dir);
    if (d == NULL) {
        return PQGATE_ERR_IO;
    }

    while ((ent = readdir(d)) != NULL) {
        size_t n = strlen(ent->d_name);
        uint8_t candidate[PQGATE_PK_LEN];
        uint8_t id[PQGATE_KEY_ID_LEN];
        pqgate_status_t st;
        int written;

        if (n < 4 || strcmp(ent->d_name + n - 3, ".pk") != 0) {
            continue;
        }
        written = snprintf(path, sizeof(path), "%s/%s", trust_dir, ent->d_name);
        if (written < 0 || (size_t)written >= sizeof(path)) {
            continue;
        }
        st = read_exact(path, candidate, PQGATE_PK_LEN);
        if (st != PQGATE_OK) {
            continue;
        }
        pqgate_key_id_from_pk(candidate, id);
        if (memcmp(id, key_id, PQGATE_KEY_ID_LEN) == 0) {
            memcpy(pk, candidate, PQGATE_PK_LEN);
            found = PQGATE_OK;
            break;
        }
    }

    closedir(d);
    return found;
}
