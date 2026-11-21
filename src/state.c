/* SPDX-License-Identifier: Apache-2.0 */
#include "state.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#  include <direct.h>
#  define pqgate_mkdir(p) _mkdir(p)
#else
#  include <unistd.h>
#  define pqgate_mkdir(p) mkdir((p), 0700)
#endif

static void key_id_hex(const uint8_t key_id[PQGATE_KEY_ID_LEN], char out[33])
{
    static const char *hex = "0123456789abcdef";
    size_t i;
    for (i = 0; i < PQGATE_KEY_ID_LEN; i++) {
        out[2 * i] = hex[(key_id[i] >> 4) & 0xf];
        out[2 * i + 1] = hex[key_id[i] & 0xf];
    }
    out[32] = '\0';
}

static pqgate_status_t ensure_dir(const char *dir)
{
    struct stat st;
    if (stat(dir, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return PQGATE_OK;
        }
        return PQGATE_ERR_IO;
    }
    if (pqgate_mkdir(dir) != 0 && errno != EEXIST) {
        return PQGATE_ERR_IO;
    }
    return PQGATE_OK;
}

static int make_path(char *path, size_t path_sz, const char *dir, const uint8_t key_id[PQGATE_KEY_ID_LEN])
{
    char hex[33];
    int n;
    key_id_hex(key_id, hex);
    n = snprintf(path, path_sz, "%s/%s.counter", dir, hex);
    return (n < 0 || (size_t)n >= path_sz) ? -1 : 0;
}

pqgate_status_t pqgate_state_load(const char *state_dir,
                                  const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                  uint32_t *last_counter)
{
    char path[512];
    FILE *f;
    unsigned long v = 0;

    if (state_dir == NULL || key_id == NULL || last_counter == NULL) {
        return PQGATE_ERR_USAGE;
    }
    *last_counter = 0;
    if (ensure_dir(state_dir) != PQGATE_OK) {
        return PQGATE_ERR_IO;
    }
    if (make_path(path, sizeof(path), state_dir, key_id) != 0) {
        return PQGATE_ERR_IO;
    }
    f = fopen(path, "r");
    if (f == NULL) {
        /* First update for this key: treat last accepted as 0. */
        return PQGATE_OK;
    }
    if (fscanf(f, "%lu", &v) != 1) {
        fclose(f);
        return PQGATE_ERR_IO;
    }
    fclose(f);
    *last_counter = (uint32_t)v;
    return PQGATE_OK;
}

pqgate_status_t pqgate_state_store(const char *state_dir,
                                   const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                   uint32_t counter)
{
    char path[512];
    char tmp[520];
    FILE *f;

    if (state_dir == NULL || key_id == NULL) {
        return PQGATE_ERR_USAGE;
    }
    if (ensure_dir(state_dir) != PQGATE_OK) {
        return PQGATE_ERR_IO;
    }
    if (make_path(path, sizeof(path), state_dir, key_id) != 0) {
        return PQGATE_ERR_IO;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return PQGATE_ERR_IO;
    }
    f = fopen(tmp, "w");
    if (f == NULL) {
        return PQGATE_ERR_IO;
    }
    if (fprintf(f, "%u\n", counter) < 0) {
        fclose(f);
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    if (fclose(f) != 0) {
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    return PQGATE_OK;
}
