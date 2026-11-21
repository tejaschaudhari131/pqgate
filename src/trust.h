/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_TRUST_H
#define PQGATE_TRUST_H

#include "pqgate/bundle.h"

/* Load a raw 1952-byte ML-DSA-65 public key from `path`. */
pqgate_status_t pqgate_trust_load_pk(const char *path, uint8_t pk[PQGATE_PK_LEN]);

/* Look up key_id in a directory of raw `*.pk` files. On success copies
 * the matching public key into `pk`.
 */
pqgate_status_t pqgate_trust_find(const char *trust_dir,
                                  const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                  uint8_t pk[PQGATE_PK_LEN]);

#endif
