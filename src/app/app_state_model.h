/* Pure application state/event model — SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_STATE_MODEL_H
#define APP_STATE_MODEL_H

/* Event types posted on the main queue. */
enum event_type {
    EVT_NONE = 0,

    /* Button events */
    EVT_BTN_SWITCH_SCREEN,
    EVT_BTN_CYCLE_THEME,
    EVT_BTN_BRIGHTNESS,
    EVT_BTN_STATUS_POPUP,

    /* Timer events */
    EVT_TICK_SENSORS,
    EVT_TICK_TIME,

    /* BLE events */
    EVT_BLE_TIME_SYNC,

    /* Internal events */
    EVT_SENSOR_DATA_READY,
    EVT_TOUCH_WAKE,
    EVT_TOUCH_UI_ACTIVITY,
    EVT_MANUAL_TIME_SET,
};

/* Controller state machine. */
enum app_state {
    STATE_INIT,
    STATE_IDLE,
    STATE_ACTIVE,
    STATE_SLEEP,
};

#endif
