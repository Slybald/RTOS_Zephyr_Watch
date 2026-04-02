/* BLE payload codec helpers — SPDX-License-Identifier: Apache-2.0 */

#include "ble/ble_codec.h"

static bool decode_payload(const void *buf, size_t len,
                           struct time_sync_payload *out)
{
    const uint8_t *bytes = buf;

    if (buf == NULL || out == NULL || len != BLE_TIME_SYNC_PAYLOAD_SIZE) {
        return false;
    }

    out->unix_utc_s = (uint32_t)bytes[0]
                    | ((uint32_t)bytes[1] << 8)
                    | ((uint32_t)bytes[2] << 16)
                    | ((uint32_t)bytes[3] << 24);
    out->utc_offset_min = (int16_t)((uint16_t)bytes[4]
                        | ((uint16_t)bytes[5] << 8));

    return (out->unix_utc_s >= MIN_VALID_TIMESTAMP &&
            out->unix_utc_s <= MAX_VALID_TIMESTAMP &&
            out->utc_offset_min >= BLE_TIME_SYNC_OFFSET_MIN &&
            out->utc_offset_min <= BLE_TIME_SYNC_OFFSET_MAX);
}

bool ble_decode_time_sync_payload(const void *buf, size_t len,
                                  struct time_sync_payload *out)
{
    return decode_payload(buf, len, out);
}

bool ble_encode_time_sync_payload(const struct time_sync_payload *in,
                                  void *buf, size_t len)
{
    uint8_t *bytes = buf;

    if (in == NULL || buf == NULL || len != BLE_TIME_SYNC_PAYLOAD_SIZE) {
        return false;
    }

    if (in->unix_utc_s < MIN_VALID_TIMESTAMP ||
        in->unix_utc_s > MAX_VALID_TIMESTAMP ||
        in->utc_offset_min < BLE_TIME_SYNC_OFFSET_MIN ||
        in->utc_offset_min > BLE_TIME_SYNC_OFFSET_MAX) {
        return false;
    }

    bytes[0] = (uint8_t)(in->unix_utc_s & 0xFFU);
    bytes[1] = (uint8_t)((in->unix_utc_s >> 8) & 0xFFU);
    bytes[2] = (uint8_t)((in->unix_utc_s >> 16) & 0xFFU);
    bytes[3] = (uint8_t)((in->unix_utc_s >> 24) & 0xFFU);
    bytes[4] = (uint8_t)(in->utc_offset_min & 0xFF);
    bytes[5] = (uint8_t)(((uint16_t)in->utc_offset_min >> 8) & 0xFFU);

    return true;
}
