/* Pure BLE policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef BLE_POLICY_H
#define BLE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

enum ble_policy_time_write_result {
    BLE_POLICY_TIME_WRITE_OK = 0,
    BLE_POLICY_TIME_WRITE_INVALID_OFFSET,
    BLE_POLICY_TIME_WRITE_INVALID_PAYLOAD,
};

enum ble_policy_security_reason {
    BLE_POLICY_SECURITY_SUCCESS = 0,
    BLE_POLICY_SECURITY_AUTH_FAIL = 1,
    BLE_POLICY_SECURITY_PIN_OR_KEY_MISSING = 2,
    BLE_POLICY_SECURITY_OOB_NOT_AVAILABLE = 3,
    BLE_POLICY_SECURITY_AUTH_REQUIREMENT = 4,
};

bool ble_policy_requires_security_level(uint8_t current_level,
                                        uint8_t required_level);
bool ble_policy_should_recover_stale_bond(int security_reason);
enum ble_policy_time_write_result ble_policy_validate_time_write(uint16_t offset,
                                                                 bool payload_valid);

#endif
