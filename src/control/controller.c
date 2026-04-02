/* Controller FSM — SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <math.h>

#include "app/app_events.h"
#include "control/checkpoint_policy.h"
#include "control/controller_runtime_policy.h"
#include "sensors/pedometer.h"
#include "time/time_utils.h"
#include "time/step_persist.h"
#include "ui/ui.h"
#include "ble/ble_service.h"
#include "time/rtc_time.h"
#include "storage/storage.h"
#include "control/controller_policy.h"
#include "control/controller.h"

LOG_MODULE_REGISTER(controller, CONFIG_LOG_DEFAULT_LEVEL);

#define SENSOR_READ_INTERVAL_ACTIVE_MS 100
#define SENSOR_READ_INTERVAL_IDLE_MS   2000
#define TIME_UPDATE_INTERVAL_MS        1000

#define LANDSCAPE_THRESHOLD       5.0f
#define ROTATION_SAMPLES_REQUIRED 2

#define DEBOUNCE_MS 200

/* Display device (set by main via controller_set_display) */
static const struct device *display_dev;

/* Auto-rotation state (controller thread only) */
static enum display_orientation rot_current = DISPLAY_ORIENTATION_ROTATED_90;
static enum display_orientation rot_target  = DISPLAY_ORIENTATION_ROTATED_90;
static uint8_t rot_sample_count;
static enum controller_power_profile current_power_profile;
static uint32_t current_sensor_interval_ms;
static atomic_t shared_power_state;

/* Shared state (inter-thread) — defined here, extern'd in app_events.h */
atomic_t ui_action_flags;
atomic_t sensor_display_dirty;
atomic_t time_display_dirty;
atomic_t display_sleeping;
atomic_t shared_step_count;
static int64_t last_activity_ms;
static bool time_tick_uses_rtc_scheduler;

/* Pedometer state */
static struct pedometer_state pedometer_ctx;
static struct step_persist_state step_persist_ctx;
static struct checkpoint_policy_state checkpoint_ctx;
static uint32_t step_count;
static uint32_t local_day_key;

/* Forward declarations */
static void input_mgr_entry(void *, void *, void *);
static void controller_entry(void *, void *, void *);
static void timer_sensors_expiry(struct k_timer *t);
static void timer_time_expiry(struct k_timer *t);
static void controller_time_tick_handler(void *user_data);
static void start_time_tick_source(bool log_selection);
static void stop_time_tick_source(void);
static void set_sensor_timer_period(uint32_t interval_ms);
static void controller_note_activity(int64_t now_ms);
static void controller_persist_steps(int64_t now_ms);
static void controller_run_periodic_checkpoint(int64_t now_ms);
static void controller_flush_checkpoint(int64_t now_ms);
static void controller_reset_daily_steps(uint32_t current_day_key, int64_t now_ms);
static void controller_process_time_tick(int64_t now_ms);
static void enter_sleep_mode(void);
static void wake_from_sleep(void);
static void controller_publish_power_state(enum controller_power_profile profile);
static enum power_state controller_public_power_state(enum controller_power_profile profile);
static enum app_state controller_execute_runtime_plan(enum app_state state,
                                                      const struct event_msg *msg,
                                                      const struct controller_runtime_plan *plan);

/* Thread definitions */
K_THREAD_DEFINE(input_mgr_tid, 1024, input_mgr_entry,
                NULL, NULL, NULL, 3, 0, 0);

K_THREAD_DEFINE(controller_tid, 4096, controller_entry,
                NULL, NULL, NULL, 5, 0, 0);

/* Timer definitions */
K_TIMER_DEFINE(timer_sensors, timer_sensors_expiry, NULL);
K_TIMER_DEFINE(timer_time,    timer_time_expiry,    NULL);

static void timer_sensors_expiry(struct k_timer *t)
{
    ARG_UNUSED(t);
    raw_input_post(RAW_TIMER_SENSORS);
}

static void timer_time_expiry(struct k_timer *t)
{
    ARG_UNUSED(t);
    raw_input_post(RAW_TIMER_TIME);
}

static void event_post_log(enum event_type type)
{
    if (event_post(type) == -EBUSY) {
        LOG_WRN("Event bus full, dropped type=%d", type);
    }
}

static void controller_time_tick_handler(void *user_data)
{
    ARG_UNUSED(user_data);
    event_post_log(EVT_TICK_TIME);
}

static void start_time_tick_source(bool log_selection)
{
    int err;

    if (time_second_tick_is_hardware_backed()) {
        err = time_second_tick_set_enabled(true);
        if (err == 0) {
            time_tick_uses_rtc_scheduler = true;
            if (log_selection) {
                LOG_INF("Time tick source: RTC hardware callback");
            }
            return;
        }

        LOG_WRN("RTC second tick unavailable at runtime (%d), using software fallback", err);
    }

    k_timer_start(&timer_time,
                  K_MSEC(TIME_UPDATE_INTERVAL_MS),
                  K_MSEC(TIME_UPDATE_INTERVAL_MS));
    time_tick_uses_rtc_scheduler = false;
    if (log_selection) {
        LOG_INF("Time tick source: software timer fallback");
    }
}

static void stop_time_tick_source(void)
{
    int err;

    if (time_tick_uses_rtc_scheduler) {
        err = time_second_tick_set_enabled(false);
        if (err && err != -ENOTSUP) {
            LOG_WRN("Failed to stop RTC second tick: %d", err);
        }
        return;
    }

    k_timer_stop(&timer_time);
}

static enum power_state controller_public_power_state(enum controller_power_profile profile)
{
    switch (profile) {
    case CONTROLLER_POWER_IDLE:
        return POWER_STATE_IDLE;
    case CONTROLLER_POWER_SLEEP:
        return POWER_STATE_SLEEP;
    case CONTROLLER_POWER_ACTIVE:
    default:
        return POWER_STATE_ACTIVE;
    }
}

static void controller_publish_power_state(enum controller_power_profile profile)
{
    atomic_set(&shared_power_state, (atomic_val_t)controller_public_power_state(profile));
}

static void controller_note_activity(int64_t now_ms)
{
    last_activity_ms = now_ms;

    if (current_power_profile != CONTROLLER_POWER_ACTIVE) {
        current_power_profile = CONTROLLER_POWER_ACTIVE;
        controller_publish_power_state(current_power_profile);
        set_sensor_timer_period(SENSOR_READ_INTERVAL_ACTIVE_MS);
    }
}

static void controller_persist_steps(int64_t now_ms)
{
    if (step_persist_should_save_on_count(&step_persist_ctx, step_count) ||
        step_persist_should_save_on_time(&step_persist_ctx, step_count, now_ms)) {
        storage_save_steps(step_count);
        step_persist_mark_saved(&step_persist_ctx, step_count, now_ms);
        checkpoint_policy_mark_steps_saved(&checkpoint_ctx, step_count);
    }
}

static void controller_run_checkpoint_internal(int64_t now_ms, bool force_steps)
{
    uint32_t now_s;

    if (time_get_unix(&now_s)) {
        storage_save_last_known_unix(now_s);
    }

    if (force_steps ||
        checkpoint_policy_should_save_steps(&checkpoint_ctx, step_count)) {
        storage_save_steps(step_count);
        step_persist_mark_saved(&step_persist_ctx, step_count, now_ms);
    }

    checkpoint_policy_mark_run(&checkpoint_ctx, step_count, now_ms);
}

static void controller_run_periodic_checkpoint(int64_t now_ms)
{
    if (!checkpoint_policy_should_run(&checkpoint_ctx, now_ms)) {
        return;
    }

    controller_run_checkpoint_internal(now_ms, false);
}

static void controller_flush_checkpoint(int64_t now_ms)
{
    controller_run_checkpoint_internal(now_ms, true);
}

static void controller_reset_daily_steps(uint32_t current_day_key, int64_t now_ms)
{
    uint32_t previous_step_count = step_count;

    if (step_count != 0U) {
        LOG_INF("[STEPS] Daily rollover -> reset");
    }

    step_count = 0U;
    pedometer_init(&pedometer_ctx);
    step_persist_init(&step_persist_ctx, 0U, now_ms);
    step_persist_mark_day(&step_persist_ctx, current_day_key);
    local_day_key = current_day_key;
    storage_save_last_local_day(current_day_key);

    if (previous_step_count != 0U) {
        storage_save_steps(step_count);
        checkpoint_policy_mark_steps_saved(&checkpoint_ctx, step_count);
    }
    ble_update_steps(step_count);
    atomic_set(&shared_step_count, (atomic_val_t)step_count);
    atomic_set(&sensor_display_dirty, 1);
}

static void controller_process_time_tick(int64_t now_ms)
{
    uint32_t now_s;
    bool ble_connected = ble_is_connected();
    enum controller_power_profile next_profile;

    atomic_set(&time_display_dirty, 1);

    if (time_get_unix(&now_s)) {
        struct time_status_snapshot time_status;
        uint32_t current_day_key;

        time_get_status(&time_status);
        current_day_key = time_utils_local_day_key(now_s, time_status.utc_offset_min);

        if (current_day_key != 0U) {
            if (local_day_key == 0U) {
                local_day_key = current_day_key;
                step_persist_mark_day(&step_persist_ctx, current_day_key);
                storage_save_last_local_day(current_day_key);
            } else if (step_persist_should_reset_day(&step_persist_ctx, current_day_key)) {
                controller_reset_daily_steps(current_day_key, now_ms);
            } else if (local_day_key != current_day_key) {
                local_day_key = current_day_key;
                step_persist_mark_day(&step_persist_ctx, current_day_key);
                storage_save_last_local_day(current_day_key);
            }
        }
    }

    controller_persist_steps(now_ms);
    controller_run_periodic_checkpoint(now_ms);

    if (ble_connected) {
        last_activity_ms = now_ms;
    }

    next_profile = controller_policy_next_profile(now_ms, last_activity_ms, ble_connected);

    switch (next_profile) {
    case CONTROLLER_POWER_SLEEP:
        if (current_power_profile != CONTROLLER_POWER_SLEEP) {
            enter_sleep_mode();
        }
        break;
    case CONTROLLER_POWER_IDLE:
        if (current_power_profile != CONTROLLER_POWER_IDLE) {
            current_power_profile = CONTROLLER_POWER_IDLE;
            controller_publish_power_state(current_power_profile);
            set_sensor_timer_period(SENSOR_READ_INTERVAL_IDLE_MS);
        }
        break;
    case CONTROLLER_POWER_ACTIVE:
    default:
        if (current_power_profile != CONTROLLER_POWER_ACTIVE) {
            current_power_profile = CONTROLLER_POWER_ACTIVE;
            controller_publish_power_state(current_power_profile);
            set_sensor_timer_period(SENSOR_READ_INTERVAL_ACTIVE_MS);
        }
        break;
    }
}

void controller_set_display(const struct device *dev)
{
    display_dev = dev;
    current_power_profile = CONTROLLER_POWER_ACTIVE;
    controller_publish_power_state(current_power_profile);
    current_sensor_interval_ms = SENSOR_READ_INTERVAL_ACTIVE_MS;
    last_activity_ms = k_uptime_get();

    /* Restore persisted step count from NVS (set to 0 if never saved). */
    step_count = storage_load_steps();
    pedometer_init(&pedometer_ctx);
    step_persist_init(&step_persist_ctx, step_count, last_activity_ms);
    checkpoint_policy_init(&checkpoint_ctx, step_count, last_activity_ms);
    local_day_key = storage_load_last_local_day();
    if (local_day_key != 0U) {
        step_persist_mark_day(&step_persist_ctx, local_day_key);
    }

    atomic_set(&ui_action_flags, 0);
    atomic_set(&sensor_display_dirty, 0);
    atomic_set(&time_display_dirty, 0);
    atomic_set(&display_sleeping, 0);
    atomic_set(&shared_step_count, (atomic_val_t)step_count);
    ble_update_steps(step_count);
    (void)time_second_tick_set_handler(controller_time_tick_handler, NULL);

    k_timer_start(&timer_sensors,
                  K_MSEC(SENSOR_READ_INTERVAL_ACTIVE_MS),
                  K_MSEC(SENSOR_READ_INTERVAL_ACTIVE_MS));

    start_time_tick_source(true);

    controller_process_time_tick(last_activity_ms);
}

static void set_sensor_timer_period(uint32_t interval_ms)
{
    if (current_sensor_interval_ms == interval_ms) {
        return;
    }

    current_sensor_interval_ms = interval_ms;
    k_timer_start(&timer_sensors, K_MSEC(interval_ms), K_MSEC(interval_ms));
}

static void enter_sleep_mode(void)
{
    LOG_INF("[FSM] IDLE → SLEEP (inactivity %llds)",
            CONTROLLER_INACTIVITY_SLEEP_MS / 1000LL);

    /* Flush a last-known time and the latest step count before sleeping. */
    controller_flush_checkpoint(k_uptime_get());

    current_power_profile = CONTROLLER_POWER_SLEEP;
    controller_publish_power_state(current_power_profile);
    k_sem_reset(&sem_display_wake);
    k_timer_stop(&timer_sensors);
    stop_time_tick_source();
    atomic_or(&ui_action_flags, UI_ACT_ENTER_SLEEP);
}

static void wake_from_sleep(void)
{
    current_power_profile = CONTROLLER_POWER_ACTIVE;
    controller_publish_power_state(current_power_profile);
    current_sensor_interval_ms = SENSOR_READ_INTERVAL_ACTIVE_MS;
    last_activity_ms = k_uptime_get();

    atomic_set(&display_sleeping, 0);
    atomic_or(&ui_action_flags, UI_ACT_EXIT_SLEEP);
    k_sem_give(&sem_display_wake);

    k_timer_start(&timer_sensors,
                  K_MSEC(SENSOR_READ_INTERVAL_ACTIVE_MS),
                  K_MSEC(SENSOR_READ_INTERVAL_ACTIVE_MS));
    start_time_tick_source(false);

    controller_process_time_tick(last_activity_ms);
    k_sem_give(&sem_sensor_start);
}

enum power_state controller_get_power_state(void)
{
    return (enum power_state)atomic_get(&shared_power_state);
}

/* ------------------------------------------------------------------ */
/* INPUT_MGR Thread (Priority 3) — Debounce + Translate               */
/* ------------------------------------------------------------------ */

static int64_t last_btn_ms[4];

static void input_mgr_entry(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
    enum raw_input raw;
    LOG_INF("[INPUT_MGR] Thread started (P3)");

    while (1) {
        k_msgq_get(&raw_input_q, &raw, K_FOREVER);

        if (raw <= RAW_BTN3) {
            int64_t now = k_uptime_get();
            if ((now - last_btn_ms[raw]) < DEBOUNCE_MS) {
                continue;
            }
            last_btn_ms[raw] = now;
        }

        switch (raw) {
        case RAW_BTN0: event_post_log(EVT_BTN_SWITCH_SCREEN); break;
        case RAW_BTN1: event_post_log(EVT_BTN_CYCLE_THEME); break;
        case RAW_BTN2: event_post_log(EVT_BTN_BRIGHTNESS); break;
        case RAW_BTN3: event_post_log(EVT_BTN_STATUS_POPUP); break;
        case RAW_TIMER_SENSORS: event_post_log(EVT_TICK_SENSORS); break;
        case RAW_TIMER_TIME: event_post_log(EVT_TICK_TIME); break;
        case RAW_TOUCH_WAKE: event_post_log(EVT_TOUCH_WAKE); break;
        case RAW_TOUCH_UI_ACTIVITY: event_post_log(EVT_TOUCH_UI_ACTIVITY); break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Controller Helpers                                                  */
/* ------------------------------------------------------------------ */

static void check_auto_rotation(const struct sensor_snapshot *snap)
{
    if (!(snap->valid_flags & SNAP_VALID_MOTION)) return;

    float axf    = snap->accel[0];
    float ayf    = snap->accel[1];
    float abs_ax = fabsf(axf);
    float abs_ay = fabsf(ayf);

    enum display_orientation new_tgt = rot_current;

    if (abs_ay > abs_ax) {
        if (ayf > LANDSCAPE_THRESHOLD) {
            new_tgt = DISPLAY_ORIENTATION_ROTATED_270;
        } else if (ayf < -LANDSCAPE_THRESHOLD) {
            new_tgt = DISPLAY_ORIENTATION_ROTATED_90;
        }
    }

    if (new_tgt != rot_target) {
        rot_target = new_tgt;
        rot_sample_count = 1;
    } else if (rot_target == rot_current) {
        rot_sample_count = 0;
    } else {
        rot_sample_count++;
    }

    if (rot_target != rot_current &&
        rot_sample_count >= ROTATION_SAMPLES_REQUIRED) {

        LOG_INF("Auto-rotation → %s",
                rot_target == DISPLAY_ORIENTATION_ROTATED_90 ? "90°" : "270°");
        rot_sample_count = 0;

        if (!display_dev) {
            return;
        }
        int err = display_set_orientation(display_dev, rot_target);
        if (err == 0) {
            rot_current = rot_target;
            atomic_or(&ui_action_flags, UI_ACT_ROTATION_CHANGE);
        } else {
            LOG_ERR("display_set_orientation failed: %d", err);
        }
    }
}

static void process_sensor_data(void)
{
    struct sensor_snapshot snap;
    int64_t now_ms = k_uptime_get();

    k_mutex_lock(&mtx_sensors, K_FOREVER);
    snap = shared_sensors;
    k_mutex_unlock(&mtx_sensors);

    if (!snap.valid_flags) return;

    if (snap.valid_flags & SNAP_VALID_ENV) {
        ble_update_env_data((int16_t)(snap.temperature * 100.0f),
                            (uint16_t)(snap.humidity * 100.0f));
    }
    if (snap.valid_flags & SNAP_VALID_PRESS) {
        ble_update_pressure((uint32_t)(snap.pressure * 1000.0f));
    }
    if (snap.valid_flags & SNAP_VALID_MOTION) {
        ble_update_motion_data(
            (int16_t)(snap.accel[0] * 100.0f), (int16_t)(snap.accel[1] * 100.0f),
            (int16_t)(snap.accel[2] * 100.0f),
            (int16_t)(snap.gyro[0] * 100.0f),  (int16_t)(snap.gyro[1] * 100.0f),
            (int16_t)(snap.gyro[2] * 100.0f));
    }

    /* Compass heading from magnetometer */
    if (snap.valid_flags & SNAP_VALID_MAG) {
        const float RAD2DEG = 57.2957795f;
        float heading = atan2f(snap.magn[1], snap.magn[0]) * RAD2DEG;
        if (heading < 0.0f) heading += 360.0f;
        ble_update_magnetometer(
            (int16_t)(snap.magn[0] * 1000.0f),
            (int16_t)(snap.magn[1] * 1000.0f),
            (int16_t)(snap.magn[2] * 1000.0f));
        ble_update_compass((int16_t)(heading * 100.0f));
    }

    if (snap.valid_flags & SNAP_VALID_MOTION) {
        bool step_detected = pedometer_process_sample(&pedometer_ctx,
                                                      snap.accel[0],
                                                      snap.accel[1],
                                                      snap.accel[2],
                                                      now_ms);

        if (step_detected) {
            step_count++;
            ble_update_steps(step_count);
            controller_note_activity(now_ms);
        }

        controller_persist_steps(now_ms);
    }

    check_auto_rotation(&snap);

    atomic_set(&shared_step_count, (atomic_val_t)step_count);
    atomic_set(&sensor_display_dirty, 1);
}

static void handle_button_event(const struct event_msg *msg)
{
    switch (msg->type) {
    case EVT_BTN_SWITCH_SCREEN:
        atomic_or(&ui_action_flags, UI_ACT_SWITCH_SCREEN);
        break;
    case EVT_BTN_CYCLE_THEME:
        atomic_or(&ui_action_flags, UI_ACT_CYCLE_THEME);
        break;
    case EVT_BTN_BRIGHTNESS:
        atomic_or(&ui_action_flags, UI_ACT_BRIGHTNESS);
        break;
    case EVT_BTN_STATUS_POPUP:
        atomic_or(&ui_action_flags, UI_ACT_STATUS_POPUP);
        break;
    default:
        return;
    }

    controller_note_activity(k_uptime_get());
}

static enum app_state controller_execute_runtime_plan(enum app_state state,
                                                      const struct event_msg *msg,
                                                      const struct controller_runtime_plan *plan)
{
    if (msg == NULL || plan == NULL) {
        return state;
    }

    state = plan->next_state;

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP) != 0U) {
        switch (plan->wake_reason) {
        case CONTROLLER_RUNTIME_WAKE_BUTTON:
            LOG_INF("[FSM] SLEEP → IDLE (button wake)");
            break;
        case CONTROLLER_RUNTIME_WAKE_TOUCH:
            LOG_INF("[FSM] SLEEP → IDLE (touch wake)");
            break;
        case CONTROLLER_RUNTIME_WAKE_UI_ACTIVITY:
            LOG_INF("[FSM] SLEEP → IDLE (ui activity)");
            break;
        case CONTROLLER_RUNTIME_WAKE_MANUAL_TIME:
            LOG_INF("[FSM] SLEEP → IDLE (manual time)");
            break;
        case CONTROLLER_RUNTIME_WAKE_NONE:
        default:
            break;
        }
        wake_from_sleep();
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_START_SENSOR_READ) != 0U) {
        k_sem_give(&sem_sensor_start);
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_PROCESS_SENSOR_DATA) != 0U) {
        process_sensor_data();
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_PROCESS_TIME_TICK) != 0U) {
        controller_process_time_tick(k_uptime_get());
        if (current_power_profile == CONTROLLER_POWER_SLEEP) {
            state = STATE_SLEEP;
        }
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC) != 0U) {
        if (time_sync_from_ble_payload(&msg->data.time_sync)) {
            controller_process_time_tick(k_uptime_get());
            if (current_power_profile == CONTROLLER_POWER_SLEEP &&
                state != STATE_SLEEP) {
                state = STATE_SLEEP;
            }
        }
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_NOTE_TOUCH_ACTIVITY) != 0U) {
        controller_note_activity(k_uptime_get());
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME) != 0U) {
        if (time_set_manual_local(&msg->data.manual_time)) {
            controller_note_activity(k_uptime_get());
            controller_process_time_tick(k_uptime_get());
            if (current_power_profile == CONTROLLER_POWER_SLEEP &&
                state != STATE_SLEEP) {
                state = STATE_SLEEP;
            }
        } else {
            LOG_WRN("Rejected manual time set event");
        }
    }

    if ((plan->effects & CONTROLLER_RUNTIME_EFFECT_HANDLE_BUTTON) != 0U) {
        handle_button_event(msg);
    }

    return state;
}


static void controller_entry(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    enum app_state state = STATE_INIT;
    struct event_msg msg;

    LOG_INF("[CONTROLLER] Thread started (P5) — FSM ready");

    while (1) {
        k_msgq_get(&event_bus, &msg, K_FOREVER);
        {
            struct controller_runtime_plan plan =
                controller_runtime_plan_event(state, msg.type);

            if (plan.reprocess_in_idle) {
                LOG_INF("[FSM] INIT → IDLE");
                last_activity_ms = k_uptime_get();
                state = STATE_IDLE;
                plan = controller_runtime_plan_event(state, msg.type);
            }

            state = controller_execute_runtime_plan(state, &msg, &plan);
        }
    } /* while (1) */
}
