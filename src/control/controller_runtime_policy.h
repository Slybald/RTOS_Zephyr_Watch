/* Pure controller runtime policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef CONTROLLER_RUNTIME_POLICY_H
#define CONTROLLER_RUNTIME_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#include "app/app_state_model.h"

enum controller_runtime_effect {
    CONTROLLER_RUNTIME_EFFECT_NONE = 0U,
    CONTROLLER_RUNTIME_EFFECT_START_SENSOR_READ = (1U << 0),
    CONTROLLER_RUNTIME_EFFECT_PROCESS_SENSOR_DATA = (1U << 1),
    CONTROLLER_RUNTIME_EFFECT_PROCESS_TIME_TICK = (1U << 2),
    CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC = (1U << 3),
    CONTROLLER_RUNTIME_EFFECT_NOTE_TOUCH_ACTIVITY = (1U << 4),
    CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME = (1U << 5),
    CONTROLLER_RUNTIME_EFFECT_HANDLE_BUTTON = (1U << 6),
    CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP = (1U << 7),
};

enum controller_runtime_wake_reason {
    CONTROLLER_RUNTIME_WAKE_NONE = 0,
    CONTROLLER_RUNTIME_WAKE_BUTTON,
    CONTROLLER_RUNTIME_WAKE_TOUCH,
    CONTROLLER_RUNTIME_WAKE_UI_ACTIVITY,
    CONTROLLER_RUNTIME_WAKE_MANUAL_TIME,
};

struct controller_runtime_plan {
    enum app_state next_state;
    uint32_t effects;
    bool reprocess_in_idle;
    enum controller_runtime_wake_reason wake_reason;
};

struct controller_runtime_plan controller_runtime_plan_event(enum app_state state,
                                                             enum event_type type);

#endif
