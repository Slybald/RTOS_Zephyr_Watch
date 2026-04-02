/*
 * Internal UI shared state.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef UI_INTERNAL_H
#define UI_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <lvgl.h>

#include "app/app_types.h"
#include "ui/ui.h"

enum ui_modal_kind {
    UI_MODAL_NONE = 0,
    UI_MODAL_STATUS,
    UI_MODAL_TIME_EDITOR,
};

struct ui_state {
    uint8_t theme_index;
    bool dark_overlay_enabled;
    bool ble_connected;
    uint32_t uptime_seconds;
    enum ui_modal_kind active_modal;
    struct system_status_snapshot system_status;

    lv_obj_t *screen_sensors;
    lv_obj_t *screen_clock;
    lv_obj_t *screen_compass;
    lv_obj_t *screen_pedometer;
    lv_obj_t *screen_diagnostics;

    lv_obj_t *overlay_layer;
    lv_obj_t *status_backdrop;
    lv_obj_t *status_modal;
    lv_obj_t *sleep_overlay;
    lv_obj_t *status_title;
    lv_obj_t *status_label;

    lv_obj_t *sensor_card_env;
    lv_obj_t *sensor_card_motion;
    lv_obj_t *sensor_badge;
    lv_obj_t *sensor_badge_label;
    lv_obj_t *datetime_pill;

    lv_obj_t *clock_panel;
    lv_obj_t *calendar_panel;

    lv_obj_t *compass_dial;
    lv_obj_t *compass_ring;
    lv_obj_t *compass_needle_north;
    lv_obj_t *compass_needle_south;
    lv_obj_t *compass_center_dot;
    lv_obj_t *compass_mark_n;
    lv_obj_t *compass_mark_e;
    lv_obj_t *compass_mark_s;
    lv_obj_t *compass_mark_w;

    lv_obj_t *pedometer_panel;
    lv_obj_t *goal_pill;
    lv_obj_t *diagnostic_badge;
    lv_obj_t *diagnostic_badge_label;
    lv_obj_t *diagnostic_card_conn_time;
    lv_obj_t *diagnostic_card_storage_power;
    lv_obj_t *diagnostic_card_sensors;
    lv_obj_t *diagnostic_card_activity;
    lv_obj_t *diagnostic_label_conn_time;
    lv_obj_t *diagnostic_label_storage_power;
    lv_obj_t *diagnostic_label_sensors;
    lv_obj_t *diagnostic_label_activity;

    lv_obj_t *label_temp_val;
    lv_obj_t *label_hum_val;
    lv_obj_t *bar_hum;
    lv_obj_t *label_press_val;
    lv_obj_t *label_accel_val;
    lv_obj_t *label_gyro_val;
    lv_obj_t *label_mag_val;
    lv_obj_t *label_datetime_small;

    lv_obj_t *arc_seconds;
    lv_obj_t *label_big_time;
    lv_obj_t *label_date;
    lv_obj_t *calendar;

    lv_obj_t *label_heading;

    lv_obj_t *arc_steps;
    lv_obj_t *label_step_count;
    lv_obj_t *label_step_goal;

    char datetime_text[32];
    char date_text[16];
    char status_text[256];
    char diagnostic_conn_time_text[256];
    char diagnostic_storage_power_text[224];
    char diagnostic_sensors_text[256];
    char diagnostic_activity_text[160];

    lv_point_precise_t compass_needle_north_points[2];
    lv_point_precise_t compass_needle_south_points[2];
};

extern struct ui_state g_ui;

const char *ui_theme_name_by_index(uint8_t index);
void ui_refresh_status_text(void);
void ui_close_calendar_panel(void);
void ui_toggle_calendar_panel(void);
void ui_hide_active_modal(void);
void ui_show_time_editor_modal(void);
void ui_hide_time_editor_modal(void);
void ui_refresh_diagnostic_screen(void);

#endif /* UI_INTERNAL_H */
