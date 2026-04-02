/* Display Thread — SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <lvgl.h>
#include <lvgl_display.h>
#include <math.h>
#include <time.h>

#include "app/app_events.h"
#include "peripherals/backlight.h"
#include "ui/ui.h"
#include "ble/ble_service.h"
#include "control/controller.h"
#include "time/rtc_time.h"
#include "storage/storage.h"
#include "time/time_utils.h"
#include "control/display_thread.h"

LOG_MODULE_REGISTER(display, CONFIG_LOG_DEFAULT_LEVEL);

#define LVGL_TASK_INTERVAL_MS 10
#define STEP_GOAL            10000U

static void display_sync_lvgl_orientation(const struct device *display_dev)
{
    lv_display_t *lvgl_display = lv_display_get_default();
    struct lvgl_disp_data *disp_data;
    struct display_capabilities caps;

    if (lvgl_display == NULL || display_dev == NULL || !device_is_ready(display_dev)) {
        return;
    }

    disp_data = (struct lvgl_disp_data *)lv_display_get_user_data(lvgl_display);
    if (disp_data == NULL) {
        return;
    }

    display_get_capabilities(display_dev, &caps);
    disp_data->cap = caps;
}

static void display_entry(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
    const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    k_sem_take(&sem_display_ready, K_FOREVER);

    LOG_INF("[DISPLAY] Thread started (P9)");

    static int last_calendar_day = -1;

    while (1) {
        if (atomic_get(&display_sleeping) != 0) {
            k_sem_take(&sem_display_wake, K_FOREVER);
            if (device_is_ready(display_dev)) {
                (void)display_blanking_off(display_dev);
            }
            backlight_set_enabled(true);
            last_calendar_day = -1;
            continue;
        }

        /* 1. Process UI actions from CONTROLLER */
        atomic_val_t actions = atomic_clear(&ui_action_flags);
        bool entering_sleep = (actions & UI_ACT_ENTER_SLEEP) != 0U;
        bool refresh_time_display = false;

        if (actions & UI_ACT_PREV_SCREEN) {
            ui_prev_screen();
            refresh_time_display = true;
        }
        if (actions & UI_ACT_SWITCH_SCREEN) {
            ui_switch_screen();
            refresh_time_display = true;
        }
        if (actions & UI_ACT_CYCLE_THEME)     ui_cycle_theme_color();
        if (actions & UI_ACT_BRIGHTNESS)      ui_toggle_brightness();
        if (actions & UI_ACT_STATUS_POPUP) {
            ui_toggle_status_popup();
            refresh_time_display = true;
        }
        if (actions & UI_ACT_EXIT_SLEEP) {
            ui_hide_sleep_overlay();
            refresh_time_display = true;
        }
        if (actions & UI_ACT_ROTATION_CHANGE) {
            display_sync_lvgl_orientation(display_dev);
            lv_obj_invalidate(lv_scr_act());
            lv_refr_now(NULL);
        }
        if (entering_sleep) {
            ui_show_sleep_overlay();
            lv_refr_now(NULL);
            backlight_set_enabled(false);
            if (device_is_ready(display_dev)) {
                (void)display_blanking_on(display_dev);
            }
            atomic_set(&display_sleeping, 1);
            continue;
        }

        /* 2. Update sensor display if new data available */
        if (atomic_cas(&sensor_display_dirty, 1, 0)) {
            struct sensor_snapshot snap;
            k_mutex_lock(&mtx_sensors, K_FOREVER);
            snap = shared_sensors;
            k_mutex_unlock(&mtx_sensors);

            if (snap.valid_flags & SNAP_VALID_ENV) {
                ui_update_temp_humidity(snap.temperature, snap.humidity);
            } else {
                ui_invalidate_temp_humidity();
            }

            if (snap.valid_flags & SNAP_VALID_PRESS) {
                ui_update_pressure(snap.pressure);
            } else {
                ui_invalidate_pressure();
            }

            if (snap.valid_flags & SNAP_VALID_MOTION) {
                ui_update_accel(snap.accel[0], snap.accel[1], snap.accel[2]);
                ui_update_gyro(snap.gyro[0], snap.gyro[1], snap.gyro[2]);
            } else {
                ui_invalidate_motion();
            }

            if (snap.valid_flags & SNAP_VALID_MAG) {
                ui_update_magnetometer(snap.magn[0], snap.magn[1],
                                       snap.magn[2]);
                {
                    const float rad2deg = 57.2957795f;
                    float heading = atan2f(snap.magn[1], snap.magn[0]) * rad2deg;
                    if (heading < 0.0f) {
                        heading += 360.0f;
                    }
                    ui_update_compass(heading);
                }
            } else {
                ui_invalidate_magnetometer();
                ui_invalidate_compass();
            }

            ui_update_steps((uint32_t)atomic_get(&shared_step_count), STEP_GOAL);
        }

        /* 3. Update time and status display on controller-driven tick */
        if (refresh_time_display || atomic_cas(&time_display_dirty, 1, 0)) {
            int64_t now_s = k_uptime_get() / 1000;
            uint32_t current_timestamp = 0U;
            bool has_current_time = time_get_unix(&current_timestamp);
            struct time_status_snapshot time_status = {0};
            struct system_status_snapshot system_status = {0};
            struct storage_status_snapshot storage_status = {0};
            struct sensor_snapshot status_snap;

            ui_update_uptime((uint32_t)now_s);
            ui_set_ble_status(ble_is_connected());
            time_get_status(&time_status);
            storage_get_status_snapshot(&storage_status);

            k_mutex_lock(&mtx_sensors, K_FOREVER);
            status_snap = shared_sensors;
            k_mutex_unlock(&mtx_sensors);

            system_status.ble_connected = ble_is_connected();
            system_status.storage_ok = storage_status.backend_ok;
            system_status.time_synced = time_status.synced;
            system_status.rtc_present = time_status.rtc_present;
            system_status.backlight_available = backlight_is_available();
            system_status.uptime_s = (uint32_t)now_s;
            system_status.last_sync_utc = time_status.last_sync_utc;
            system_status.utc_offset_min = time_status.utc_offset_min;
            system_status.last_rtc_error = time_status.last_rtc_error;
            system_status.last_local_day = storage_load_last_local_day();
            system_status.step_count = (uint32_t)atomic_get(&shared_step_count);
            system_status.sensor_ready_mask = status_snap.valid_flags;
            system_status.sensor_error_mask = SNAP_VALID_ALL & ~status_snap.valid_flags;
            system_status.theme_index = storage_load_theme();
            system_status.time_source = time_status.source;
            system_status.rtc_health = time_status.rtc_health;
            system_status.power_state = controller_get_power_state();
            system_status.latest_sensors = status_snap;
            system_status.storage = storage_status;
            ui_update_system_status(&system_status);

            if (has_current_time) {
                struct civil_datetime local_dt;

                if (time_utils_unix_to_local_datetime(current_timestamp,
                                                      time_status.utc_offset_min,
                                                      &local_dt)) {
                    ui_update_datetime(local_dt.year, local_dt.month, local_dt.day,
                                       local_dt.hour, local_dt.minute, local_dt.second);

                    if (local_dt.day != last_calendar_day) {
                        last_calendar_day = local_dt.day;
                        ui_update_calendar(local_dt.year, local_dt.month, local_dt.day);
                    }
                }
            }
        }

        if (actions & UI_ACT_EXIT_SLEEP) {
            lv_obj_invalidate(lv_scr_act());
            lv_refr_now(NULL);
        }

        /* 4. LVGL task handler */
        lv_task_handler();

        /* 5. Yield CPU — 10 ms (100 Hz refresh) */
        k_msleep(LVGL_TASK_INTERVAL_MS);
    }
}

K_THREAD_DEFINE(display_tid, 10240, display_entry,
                NULL, NULL, NULL, 9, 0, 0);
