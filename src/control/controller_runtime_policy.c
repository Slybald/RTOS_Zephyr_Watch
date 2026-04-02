/* Pure controller runtime policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "control/controller_runtime_policy.h"

static bool controller_runtime_is_button_event(enum event_type type)
{
    return type >= EVT_BTN_SWITCH_SCREEN && type <= EVT_BTN_STATUS_POPUP;
}

struct controller_runtime_plan controller_runtime_plan_event(enum app_state state,
                                                             enum event_type type)
{
    struct controller_runtime_plan plan = {
        .next_state = state,
        .effects = CONTROLLER_RUNTIME_EFFECT_NONE,
        .reprocess_in_idle = false,
        .wake_reason = CONTROLLER_RUNTIME_WAKE_NONE,
    };

    if (state == STATE_INIT) {
        plan.next_state = STATE_IDLE;
        plan.reprocess_in_idle = true;
        return plan;
    }

    switch (state) {
    case STATE_IDLE:
        if (type == EVT_TICK_SENSORS) {
            plan.next_state = STATE_ACTIVE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_START_SENSOR_READ;
        } else if (type == EVT_SENSOR_DATA_READY) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_PROCESS_SENSOR_DATA;
        } else if (type == EVT_TICK_TIME) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_PROCESS_TIME_TICK;
        } else if (type == EVT_BLE_TIME_SYNC) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC;
        } else if (type == EVT_TOUCH_WAKE || type == EVT_TOUCH_UI_ACTIVITY) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_NOTE_TOUCH_ACTIVITY;
        } else if (type == EVT_MANUAL_TIME_SET) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME;
        } else if (controller_runtime_is_button_event(type)) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_HANDLE_BUTTON;
        }
        break;

    case STATE_ACTIVE:
        if (type == EVT_SENSOR_DATA_READY) {
            plan.next_state = STATE_IDLE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_PROCESS_SENSOR_DATA;
        } else if (type == EVT_TICK_TIME) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_PROCESS_TIME_TICK;
        } else if (type == EVT_BLE_TIME_SYNC) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC;
        } else if (type == EVT_TOUCH_WAKE || type == EVT_TOUCH_UI_ACTIVITY) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_NOTE_TOUCH_ACTIVITY;
        } else if (type == EVT_MANUAL_TIME_SET) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME;
        } else if (controller_runtime_is_button_event(type)) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_HANDLE_BUTTON;
        }
        break;

    case STATE_SLEEP:
        if (controller_runtime_is_button_event(type)) {
            plan.next_state = STATE_IDLE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP;
            plan.wake_reason = CONTROLLER_RUNTIME_WAKE_BUTTON;
        } else if (type == EVT_TOUCH_WAKE) {
            plan.next_state = STATE_IDLE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP;
            plan.wake_reason = CONTROLLER_RUNTIME_WAKE_TOUCH;
        } else if (type == EVT_TOUCH_UI_ACTIVITY) {
            plan.next_state = STATE_IDLE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP;
            plan.wake_reason = CONTROLLER_RUNTIME_WAKE_UI_ACTIVITY;
        } else if (type == EVT_BLE_TIME_SYNC) {
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC;
        } else if (type == EVT_MANUAL_TIME_SET) {
            plan.next_state = STATE_IDLE;
            plan.effects |= CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP |
                            CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME;
            plan.wake_reason = CONTROLLER_RUNTIME_WAKE_MANUAL_TIME;
        }
        break;

    case STATE_INIT:
    default:
        break;
    }

    return plan;
}
