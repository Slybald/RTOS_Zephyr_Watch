/* Pure storage migration helpers — SPDX-License-Identifier: Apache-2.0 */

#include "storage/storage_migration.h"

bool storage_migration_is_complete_read(ssize_t read_result, size_t expected_len)
{
    return (read_result >= 0) && ((size_t)read_result == expected_len);
}

bool storage_migration_decode_u8(const void *buf, size_t len, uint8_t *out,
                                 enum storage_decode_state *state)
{
    const uint8_t *bytes = buf;
    uint32_t value;

    if (out == NULL || state == NULL || buf == NULL) {
        return false;
    }

    if (len == sizeof(uint8_t)) {
        *out = bytes[0];
        *state = STORAGE_DECODE_OK;
        return true;
    }

    if (len == sizeof(uint32_t)) {
        value = (uint32_t)bytes[0]
              | ((uint32_t)bytes[1] << 8)
              | ((uint32_t)bytes[2] << 16)
              | ((uint32_t)bytes[3] << 24);
        if (value > UINT8_MAX) {
            *state = STORAGE_DECODE_CORRUPT;
            return false;
        }
        *out = (uint8_t)value;
        *state = STORAGE_DECODE_LEGACY;
        return true;
    }

    *state = STORAGE_DECODE_CORRUPT;
    return false;
}

bool storage_migration_decode_u32(const void *buf, size_t len, uint32_t *out,
                                  enum storage_decode_state *state)
{
    const uint8_t *bytes = buf;

    if (out == NULL || state == NULL || buf == NULL) {
        return false;
    }

    if (len != sizeof(uint32_t)) {
        *state = STORAGE_DECODE_CORRUPT;
        return false;
    }

    *out = (uint32_t)bytes[0]
         | ((uint32_t)bytes[1] << 8)
         | ((uint32_t)bytes[2] << 16)
         | ((uint32_t)bytes[3] << 24);
    *state = STORAGE_DECODE_OK;
    return true;
}

bool storage_migration_decode_i16(const void *buf, size_t len, int16_t *out,
                                  enum storage_decode_state *state)
{
    const uint8_t *bytes = buf;
    int32_t legacy_value;

    if (out == NULL || state == NULL || buf == NULL) {
        return false;
    }

    if (len == sizeof(int16_t)) {
        *out = (int16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
        *state = STORAGE_DECODE_OK;
        return true;
    }

    if (len == sizeof(int32_t)) {
        legacy_value = (int32_t)((uint32_t)bytes[0]
                     | ((uint32_t)bytes[1] << 8)
                     | ((uint32_t)bytes[2] << 16)
                     | ((uint32_t)bytes[3] << 24));
        if (legacy_value < INT16_MIN || legacy_value > INT16_MAX) {
            *state = STORAGE_DECODE_CORRUPT;
            return false;
        }
        *out = (int16_t)legacy_value;
        *state = STORAGE_DECODE_LEGACY;
        return true;
    }

    *state = STORAGE_DECODE_CORRUPT;
    return false;
}

enum storage_migration_state storage_migration_classify(bool backend_ok,
                                                        uint32_t legacy_mask,
                                                        uint32_t defaults_mask)
{
    if (!backend_ok) {
        return STORAGE_MIGRATION_BACKEND_ERROR;
    }

    if (legacy_mask != 0U) {
        return STORAGE_MIGRATION_MIGRATED_LEGACY;
    }

    if (defaults_mask != 0U) {
        return STORAGE_MIGRATION_DEFAULTS_USED;
    }

    return STORAGE_MIGRATION_OK;
}
