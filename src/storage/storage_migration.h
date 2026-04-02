/* Pure storage migration helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef STORAGE_MIGRATION_H
#define STORAGE_MIGRATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include "app/app_types.h"

enum storage_decode_state {
    STORAGE_DECODE_OK = 0,
    STORAGE_DECODE_LEGACY,
    STORAGE_DECODE_CORRUPT,
};

enum storage_status_mask {
    STORAGE_STATUS_THEME          = (1U << 0),
    STORAGE_STATUS_STEPS          = (1U << 1),
    STORAGE_STATUS_LAST_SYNC      = (1U << 2),
    STORAGE_STATUS_UTC_OFFSET     = (1U << 3),
    STORAGE_STATUS_LAST_LOCAL_DAY = (1U << 4),
    STORAGE_STATUS_LAST_KNOWN_UTC = (1U << 5),
};

bool storage_migration_decode_u8(const void *buf, size_t len, uint8_t *out,
                                 enum storage_decode_state *state);
bool storage_migration_decode_u32(const void *buf, size_t len, uint32_t *out,
                                  enum storage_decode_state *state);
bool storage_migration_decode_i16(const void *buf, size_t len, int16_t *out,
                                  enum storage_decode_state *state);
bool storage_migration_is_complete_read(ssize_t read_result, size_t expected_len);
enum storage_migration_state storage_migration_classify(bool backend_ok,
                                                        uint32_t legacy_mask,
                                                        uint32_t defaults_mask);

#endif
