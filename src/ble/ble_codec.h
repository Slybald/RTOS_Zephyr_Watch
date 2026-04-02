/* BLE payload codec helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef BLE_CODEC_H
#define BLE_CODEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app/app_types.h"

#define BLE_TIME_SYNC_PAYLOAD_SIZE 6U
#define BLE_TIME_SYNC_OFFSET_MIN   TIME_SYNC_UTC_OFFSET_MIN
#define BLE_TIME_SYNC_OFFSET_MAX   TIME_SYNC_UTC_OFFSET_MAX

bool ble_decode_time_sync_payload(const void *buf, size_t len,
                                  struct time_sync_payload *out);
bool ble_encode_time_sync_payload(const struct time_sync_payload *in,
                                  void *buf, size_t len);

#endif
