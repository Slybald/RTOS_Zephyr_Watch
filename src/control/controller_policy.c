/* Pure controller power policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "control/controller_policy.h"

enum controller_power_profile controller_policy_next_profile(int64_t now_ms,
                                                             int64_t last_activity_ms,
                                                             bool ble_connected)
{
    int64_t inactive_ms;

    if (ble_connected) {
        return CONTROLLER_POWER_ACTIVE;
    }

    inactive_ms = now_ms - last_activity_ms;
    if (inactive_ms >= CONTROLLER_INACTIVITY_SLEEP_MS) {
        return CONTROLLER_POWER_SLEEP;
    }
    if (inactive_ms >= CONTROLLER_INACTIVITY_SLOWDOWN_MS) {
        return CONTROLLER_POWER_IDLE;
    }
    return CONTROLLER_POWER_ACTIVE;
}
