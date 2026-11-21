/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PQGATE_STATE_H
#define PQGATE_STATE_H

#include "pqgate/bundle.h"

#include <stdint.h>

pqgate_status_t pqgate_state_load(const char *state_dir,
                                  const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                  uint32_t *last_counter);

pqgate_status_t pqgate_state_store(const char *state_dir,
                                   const uint8_t key_id[PQGATE_KEY_ID_LEN],
                                   uint32_t counter);

#endif
