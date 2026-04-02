/* Pure BLE policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "ble/ble_policy.h"

bool ble_policy_requires_security_level(uint8_t current_level,
                                        uint8_t required_level)
{
    return current_level < required_level;
}

bool ble_policy_should_recover_stale_bond(int security_reason)
{
    return security_reason == BLE_POLICY_SECURITY_AUTH_REQUIREMENT ||
           security_reason == BLE_POLICY_SECURITY_PIN_OR_KEY_MISSING;
}

enum ble_policy_time_write_result ble_policy_validate_time_write(uint16_t offset,
                                                                 bool payload_valid)
{
    if (offset != 0U) {
        return BLE_POLICY_TIME_WRITE_INVALID_OFFSET;
    }

    if (!payload_valid) {
        return BLE_POLICY_TIME_WRITE_INVALID_PAYLOAD;
    }

    return BLE_POLICY_TIME_WRITE_OK;
}
