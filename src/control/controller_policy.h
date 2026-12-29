/* Pure controller power policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef CONTROLLER_POLICY_H
#define CONTROLLER_POLICY_H

#include <stdbool.h>
#include <stdint.h>

enum controller_power_profile {
    CONTROLLER_POWER_ACTIVE = 0,
    CONTROLLER_POWER_IDLE,
    CONTROLLER_POWER_SLEEP,
};

#define CONTROLLER_INACTIVITY_SLOWDOWN_MS 30000LL
#define CONTROLLER_INACTIVITY_SLEEP_MS   120000LL

#define SENSOR_READ_INTERVAL_ACTIVE_MS 100
/* Le podomètre a besoin de la même cadence au repos : à 2000 ms il perd presque tous les pas. */
#define SENSOR_READ_INTERVAL_IDLE_MS   SENSOR_READ_INTERVAL_ACTIVE_MS

enum controller_power_profile controller_policy_next_profile(int64_t now_ms,
                                                             int64_t last_activity_ms,
                                                             bool ble_connected);

#endif
