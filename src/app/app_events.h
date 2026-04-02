/*
 * Shared event types and kernel objects.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef APP_EVENTS_H
#define APP_EVENTS_H

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/atomic.h>
#include <errno.h>
#include <stdbool.h>

#include "app/app_types.h"
#include "app/app_state_model.h"

/* Message format stored in the event queue. */
struct event_msg {
    enum event_type type;
    union {
        uint32_t timestamp;   /* Payload compat pour EVT_BLE_TIME_SYNC       */
        struct time_sync_payload time_sync; /* Payload BLE canonique        */
        struct civil_datetime manual_time; /* Réglage manuel local         */
        uint8_t  value;       /* Payload générique                           */
    } data;
};

/* Raw inputs posted by interrupts and timers. */
enum raw_input {
    RAW_BTN0,
    RAW_BTN1,
    RAW_BTN2,
    RAW_BTN3,
    RAW_TIMER_SENSORS,
    RAW_TIMER_TIME,
    RAW_TOUCH_WAKE,
    RAW_TOUCH_UI_ACTIVITY,
};

/* Atomic UI actions posted by the controller. */
#define UI_ACT_SWITCH_SCREEN   BIT(0)
#define UI_ACT_CYCLE_THEME     BIT(1)
#define UI_ACT_BRIGHTNESS      BIT(2)
#define UI_ACT_STATUS_POPUP    BIT(3)
#define UI_ACT_ROTATION_CHANGE BIT(4)
#define UI_ACT_ENTER_SLEEP     BIT(5)
#define UI_ACT_EXIT_SLEEP      BIT(6)
#define UI_ACT_PREV_SCREEN     BIT(7)

/* Shared kernel objects. */
extern struct k_msgq event_bus;        /* Bus principal d'événements     */
extern struct k_msgq raw_input_q;      /* File ISR/Timer → INPUT_MGR     */
extern struct k_sem  sem_sensor_start; /* CONTROLLER → SENSORS           */
extern struct k_sem  sem_display_ready;/* main() → DISPLAY               */
extern struct k_sem  sem_display_wake; /* CONTROLLER → DISPLAY wake      */
extern struct k_mutex mtx_sensors;     /* Protection shared_sensors      */

extern struct sensor_snapshot shared_sensors;

extern atomic_t ui_action_flags;
extern atomic_t sensor_display_dirty;
extern atomic_t time_display_dirty;
extern atomic_t display_sleeping;
extern atomic_t shared_step_count;

/* Small queue helpers. */

/** Poster un événement simple (sans données) sur l'event bus.
 *  Returns -EBUSY if queue full. Caller in thread context should log on failure.
 */
static inline int event_post(enum event_type type)
{
    struct event_msg msg = { .type = type };
    return k_msgq_put(&event_bus, &msg, K_NO_WAIT);
}

/** Poster un événement avec payload uint32 sur l'event bus.
 *  Returns -EBUSY if queue full. Caller in thread context should log on failure.
 */
static inline int event_post_val(enum event_type type, uint32_t val)
{
    struct event_msg msg = { .type = type, .data = { .timestamp = val } };
    return k_msgq_put(&event_bus, &msg, K_NO_WAIT);
}

/** Poster un événement avec payload temps structuré sur l'event bus.
 *  Returns -EBUSY if queue full. Caller in thread context should log on failure.
 */
static inline int event_post_time_sync(const struct time_sync_payload *payload)
{
    struct event_msg msg = { .type = EVT_BLE_TIME_SYNC };

    if (payload == NULL) {
        return -EINVAL;
    }

    msg.data.time_sync = *payload;
    return k_msgq_put(&event_bus, &msg, K_NO_WAIT);
}

static inline int event_post_manual_time(const struct civil_datetime *manual_time)
{
    struct event_msg msg = { .type = EVT_MANUAL_TIME_SET };

    if (manual_time == NULL) {
        return -EINVAL;
    }

    msg.data.manual_time = *manual_time;
    return k_msgq_put(&event_bus, &msg, K_NO_WAIT);
}

/** Poster un input brut (ISR-safe, K_NO_WAIT).
 *  Perte possible si file pleine (pas de log depuis ISR).
 */
static inline int raw_input_post(enum raw_input input)
{
    return k_msgq_put(&raw_input_q, &input, K_NO_WAIT);
}

#endif /* APP_EVENTS_H */
