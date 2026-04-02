/*
 * UI implementation.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui/ui_internal.h"
#include "app/app_events.h"
#include "time/rtc_time.h"
#include "storage/storage.h"
#include "time/time_utils.h"

#include <zephyr/logging/log.h>

#include <lvgl.h>
#include <math.h>
#include <stdio.h>

LOG_MODULE_REGISTER(ui, CONFIG_LOG_DEFAULT_LEVEL);

#define THEME_COUNT 4
#define UI_SCREEN_SIDE_MARGIN 14
#define UI_HEADER_TITLE_Y 8
#define UI_HEADER_HINT_Y 28
#define UI_TOP_CONTENT_Y 18
#define UI_CARD_GAP_Y 8
#define UI_BOTTOM_PILL_Y -8
#define UI_DIAGNOSTIC_CARD_Y 16
#define UI_DIAGNOSTIC_CARD_H 42
#define UI_DIAGNOSTIC_CARD_GAP 6
#define TIME_EDITOR_YEAR_MIN 2024
#define TIME_EDITOR_YEAR_MAX 2099

enum time_editor_field {
    TIME_EDITOR_FIELD_YEAR = 0,
    TIME_EDITOR_FIELD_MONTH,
    TIME_EDITOR_FIELD_DAY,
    TIME_EDITOR_FIELD_HOUR,
    TIME_EDITOR_FIELD_MINUTE,
    TIME_EDITOR_FIELD_COUNT,
};

struct theme_palette {
    uint32_t accent;
    uint32_t tint;
    const char *name;
};

static const struct theme_palette theme_palettes[THEME_COUNT] = {
    {0x64D8FF, 0x102733, "Cyan"},
    {0x7EDC8B, 0x142A1A, "Green"},
    {0xFFB45E, 0x2F2113, "Orange"},
    {0xF25CFF, 0x2B1530, "Magenta"},
};

static lv_obj_t *time_editor_backdrop;
static lv_obj_t *time_editor_modal;
static lv_obj_t *time_editor_title_label;
static lv_obj_t *time_editor_selected_label;
static lv_obj_t *time_editor_preview_date_label;
static lv_obj_t *time_editor_preview_time_label;
static lv_obj_t *time_editor_field_buttons[TIME_EDITOR_FIELD_COUNT];
static lv_obj_t *time_editor_field_labels[TIME_EDITOR_FIELD_COUNT];
static lv_obj_t *time_editor_minus_button;
static lv_obj_t *time_editor_plus_button;
static lv_obj_t *time_editor_cancel_button;
static lv_obj_t *time_editor_save_button;
static struct civil_datetime time_editor_draft = {
    .year = TIME_EDITOR_YEAR_MIN,
    .month = 1,
    .day = 1,
    .hour = 0,
    .minute = 0,
    .second = 0,
};
static enum time_editor_field time_editor_selected_field = TIME_EDITOR_FIELD_YEAR;
static char time_editor_date_text[16];
static char time_editor_time_text[8];

/* Convert RGB colors to the display format. */
static inline uint32_t fix_color(uint32_t color)
{
    return ((color & 0xFF0000) >> 16) |
           (color & 0x00FF00) |
           ((color & 0x0000FF) << 16);
}

static inline lv_color_t color_hex(uint32_t color)
{
    return lv_color_hex(fix_color(color));
}

struct ui_state g_ui;

#define theme_index g_ui.theme_index
#define dark_overlay_enabled g_ui.dark_overlay_enabled
#define ble_connected g_ui.ble_connected
#define uptime_seconds g_ui.uptime_seconds
#define screen_sensors g_ui.screen_sensors
#define screen_clock g_ui.screen_clock
#define screen_compass g_ui.screen_compass
#define screen_pedometer g_ui.screen_pedometer
#define screen_diagnostics g_ui.screen_diagnostics
#define overlay_layer g_ui.overlay_layer
#define status_backdrop g_ui.status_backdrop
#define status_modal g_ui.status_modal
#define sleep_overlay g_ui.sleep_overlay
#define status_title g_ui.status_title
#define status_label g_ui.status_label
#define sensor_card_env g_ui.sensor_card_env
#define sensor_card_motion g_ui.sensor_card_motion
#define sensor_badge g_ui.sensor_badge
#define sensor_badge_label g_ui.sensor_badge_label
#define datetime_pill g_ui.datetime_pill
#define clock_panel g_ui.clock_panel
#define calendar_panel g_ui.calendar_panel
#define compass_dial g_ui.compass_dial
#define compass_ring g_ui.compass_ring
#define compass_needle_north g_ui.compass_needle_north
#define compass_needle_south g_ui.compass_needle_south
#define compass_center_dot g_ui.compass_center_dot
#define compass_mark_n g_ui.compass_mark_n
#define compass_mark_e g_ui.compass_mark_e
#define compass_mark_s g_ui.compass_mark_s
#define compass_mark_w g_ui.compass_mark_w
#define pedometer_panel g_ui.pedometer_panel
#define goal_pill g_ui.goal_pill
#define diagnostic_badge g_ui.diagnostic_badge
#define diagnostic_badge_label g_ui.diagnostic_badge_label
#define diagnostic_card_conn_time g_ui.diagnostic_card_conn_time
#define diagnostic_card_storage_power g_ui.diagnostic_card_storage_power
#define diagnostic_card_sensors g_ui.diagnostic_card_sensors
#define diagnostic_card_activity g_ui.diagnostic_card_activity
#define diagnostic_label_conn_time g_ui.diagnostic_label_conn_time
#define diagnostic_label_storage_power g_ui.diagnostic_label_storage_power
#define diagnostic_label_sensors g_ui.diagnostic_label_sensors
#define diagnostic_label_activity g_ui.diagnostic_label_activity
#define label_temp_val g_ui.label_temp_val
#define label_hum_val g_ui.label_hum_val
#define bar_hum g_ui.bar_hum
#define label_press_val g_ui.label_press_val
#define label_accel_val g_ui.label_accel_val
#define label_gyro_val g_ui.label_gyro_val
#define label_mag_val g_ui.label_mag_val
#define label_datetime_small g_ui.label_datetime_small
#define arc_seconds g_ui.arc_seconds
#define label_big_time g_ui.label_big_time
#define label_date g_ui.label_date
#define calendar g_ui.calendar
#define label_heading g_ui.label_heading
#define arc_steps g_ui.arc_steps
#define label_step_count g_ui.label_step_count
#define label_step_goal g_ui.label_step_goal
#define datetime_text g_ui.datetime_text
#define date_text g_ui.date_text
#define status_text g_ui.status_text
#define diagnostic_conn_time_text g_ui.diagnostic_conn_time_text
#define diagnostic_storage_power_text g_ui.diagnostic_storage_power_text
#define diagnostic_sensors_text g_ui.diagnostic_sensors_text
#define diagnostic_activity_text g_ui.diagnostic_activity_text
#define compass_needle_north_points g_ui.compass_needle_north_points
#define compass_needle_south_points g_ui.compass_needle_south_points

/* Theme and styles */
static lv_style_t style_card;
static lv_style_t style_title;
static lv_style_t style_muted;
static lv_style_t style_small;
static lv_style_t style_small_muted;

/* Circular navigation order: sensors -> clock -> compass -> pedometer -> diagnostics */
static int current_screen_idx;

static const struct theme_palette *get_theme_palette(void)
{
    return &theme_palettes[theme_index];
}

static lv_color_t get_accent_color(void)
{
    return color_hex(get_theme_palette()->accent);
}

static lv_color_t get_tint_color(void)
{
    return color_hex(get_theme_palette()->tint);
}

const char *ui_theme_name_by_index(uint8_t index)
{
    if (index < THEME_COUNT) {
        return theme_palettes[index].name;
    }

    return theme_palettes[0].name;
}

static const char *time_editor_field_name(enum time_editor_field field)
{
    switch (field) {
    case TIME_EDITOR_FIELD_YEAR:
        return "Year";
    case TIME_EDITOR_FIELD_MONTH:
        return "Month";
    case TIME_EDITOR_FIELD_DAY:
        return "Day";
    case TIME_EDITOR_FIELD_HOUR:
        return "Hour";
    case TIME_EDITOR_FIELD_MINUTE:
    default:
        return "Minute";
    }
}

static int wrap_value(int value, int min_value, int max_value)
{
    if (value < min_value) {
        return max_value;
    }

    if (value > max_value) {
        return min_value;
    }

    return value;
}

static void time_editor_clamp_draft(void)
{
    time_editor_draft.year = CLAMP(time_editor_draft.year,
                                   TIME_EDITOR_YEAR_MIN,
                                   TIME_EDITOR_YEAR_MAX);
    time_editor_draft.month = CLAMP(time_editor_draft.month, 1, 12);
    time_utils_clamp_day_of_month(&time_editor_draft);
    time_editor_draft.hour = CLAMP(time_editor_draft.hour, 0, 23);
    time_editor_draft.minute = CLAMP(time_editor_draft.minute, 0, 59);
    time_editor_draft.second = 0;
}

static void time_editor_seed_from_current_time(void)
{
    struct time_status_snapshot status = {0};
    uint32_t current_timestamp = MIN_VALID_TIMESTAMP;
    int16_t utc_offset_min = 0;

    time_get_status(&status);
    if (status.utc_offset_min >= TIME_SYNC_UTC_OFFSET_MIN &&
        status.utc_offset_min <= TIME_SYNC_UTC_OFFSET_MAX) {
        utc_offset_min = status.utc_offset_min;
    }

    if (!time_get_unix(&current_timestamp)) {
        current_timestamp = MIN_VALID_TIMESTAMP;
    }

    if (!time_utils_unix_to_local_datetime(current_timestamp,
                                           utc_offset_min,
                                           &time_editor_draft)) {
        time_editor_draft = (struct civil_datetime) {
            .year = TIME_EDITOR_YEAR_MIN,
            .month = 1,
            .day = 1,
            .hour = 0,
            .minute = 0,
            .second = 0,
        };
    }

    time_editor_draft.second = 0;
    time_editor_clamp_draft();
}

static void ui_refresh_time_editor_modal(void)
{
    uint32_t idx;
    lv_color_t accent = get_accent_color();
    lv_color_t tint = get_tint_color();

    if (time_editor_modal == NULL) {
        return;
    }

    time_editor_clamp_draft();

    (void)snprintf(time_editor_date_text, sizeof(time_editor_date_text),
                   "%04d-%02d-%02d",
                   time_editor_draft.year,
                   time_editor_draft.month,
                   time_editor_draft.day);
    (void)snprintf(time_editor_time_text, sizeof(time_editor_time_text),
                   "%02d:%02d",
                   time_editor_draft.hour,
                   time_editor_draft.minute);

    if (time_editor_title_label != NULL) {
        lv_obj_set_style_text_color(time_editor_title_label, accent, 0);
    }
    if (time_editor_selected_label != NULL) {
        lv_label_set_text_fmt(time_editor_selected_label,
                              "Selected: %s",
                              time_editor_field_name(time_editor_selected_field));
        lv_obj_set_style_text_color(time_editor_selected_label,
                                    color_hex(0xD5DEE7), 0);
    }
    if (time_editor_preview_date_label != NULL) {
        lv_label_set_text(time_editor_preview_date_label, time_editor_date_text);
    }
    if (time_editor_preview_time_label != NULL) {
        lv_label_set_text(time_editor_preview_time_label, time_editor_time_text);
        lv_obj_set_style_text_color(time_editor_preview_time_label, accent, 0);
    }

    for (idx = 0U; idx < TIME_EDITOR_FIELD_COUNT; idx++) {
        const bool selected = idx == (uint32_t)time_editor_selected_field;

        if (time_editor_field_buttons[idx] != NULL) {
            lv_obj_set_style_border_color(time_editor_field_buttons[idx],
                                          selected ? accent : color_hex(0x28313B),
                                          0);
            lv_obj_set_style_bg_color(time_editor_field_buttons[idx],
                                      selected ? tint : color_hex(0x0F141A),
                                      0);
            lv_obj_set_style_bg_grad_color(time_editor_field_buttons[idx],
                                           selected ? color_hex(0x10161D) :
                                                      color_hex(0x090C10),
                                           0);
        }
        if (time_editor_field_labels[idx] != NULL) {
            lv_obj_set_style_text_color(time_editor_field_labels[idx],
                                        selected ? accent : color_hex(0xF2F5F8),
                                        0);
        }
    }

    if (time_editor_minus_button != NULL) {
        lv_obj_set_style_border_color(time_editor_minus_button, accent, 0);
    }
    if (time_editor_plus_button != NULL) {
        lv_obj_set_style_border_color(time_editor_plus_button, accent, 0);
    }
    if (time_editor_save_button != NULL) {
        lv_obj_set_style_border_color(time_editor_save_button, accent, 0);
        lv_obj_set_style_bg_color(time_editor_save_button, tint, 0);
    }
    if (time_editor_cancel_button != NULL) {
        lv_obj_set_style_border_color(time_editor_cancel_button, color_hex(0x4A5563), 0);
    }
}

void ui_hide_time_editor_modal(void)
{
    if (time_editor_modal != NULL) {
        lv_obj_add_flag(time_editor_modal, LV_OBJ_FLAG_HIDDEN);
    }
    if (time_editor_backdrop != NULL) {
        lv_obj_add_flag(time_editor_backdrop, LV_OBJ_FLAG_HIDDEN);
    }
}

void ui_show_time_editor_modal(void)
{
    if (time_editor_modal == NULL || time_editor_backdrop == NULL) {
        return;
    }

    ui_close_calendar_panel();
    ui_hide_active_modal();
    time_editor_seed_from_current_time();
    time_editor_selected_field = TIME_EDITOR_FIELD_YEAR;
    ui_refresh_time_editor_modal();

    lv_obj_clear_flag(time_editor_backdrop, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(time_editor_backdrop);
    lv_obj_clear_flag(time_editor_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(time_editor_modal);
    g_ui.active_modal = UI_MODAL_TIME_EDITOR;
}

static void touch_toggle_calendar_cb(lv_event_t *e)
{
    (void)e;

    if (g_ui.active_modal != UI_MODAL_NONE) {
        return;
    }

    ui_toggle_calendar_panel();
}

static void touch_open_time_editor_cb(lv_event_t *e)
{
    (void)e;
    ui_show_time_editor_modal();
}

static void touch_close_active_modal_cb(lv_event_t *e)
{
    (void)e;
    ui_hide_active_modal();
}

static void time_editor_select_field_cb(lv_event_t *e)
{
    uintptr_t field = (uintptr_t)lv_event_get_user_data(e);

    if (field >= TIME_EDITOR_FIELD_COUNT) {
        return;
    }

    time_editor_selected_field = (enum time_editor_field)field;
    ui_refresh_time_editor_modal();
}

static void time_editor_adjust_selected_field(int delta)
{
    int max_day;

    switch (time_editor_selected_field) {
    case TIME_EDITOR_FIELD_YEAR:
        time_editor_draft.year = CLAMP(time_editor_draft.year + delta,
                                       TIME_EDITOR_YEAR_MIN,
                                       TIME_EDITOR_YEAR_MAX);
        time_utils_clamp_day_of_month(&time_editor_draft);
        break;
    case TIME_EDITOR_FIELD_MONTH:
        time_editor_draft.month = wrap_value(time_editor_draft.month + delta, 1, 12);
        time_utils_clamp_day_of_month(&time_editor_draft);
        break;
    case TIME_EDITOR_FIELD_DAY:
        max_day = time_utils_days_in_month(time_editor_draft.year,
                                           time_editor_draft.month);
        if (max_day <= 0) {
            max_day = 31;
        }
        time_editor_draft.day = wrap_value(time_editor_draft.day + delta, 1, max_day);
        break;
    case TIME_EDITOR_FIELD_HOUR:
        time_editor_draft.hour = wrap_value(time_editor_draft.hour + delta, 0, 23);
        break;
    case TIME_EDITOR_FIELD_MINUTE:
    default:
        time_editor_draft.minute = wrap_value(time_editor_draft.minute + delta, 0, 59);
        break;
    }

    time_editor_draft.second = 0;
}

static void time_editor_adjust_cb(lv_event_t *e)
{
    intptr_t delta = (intptr_t)lv_event_get_user_data(e);

    time_editor_adjust_selected_field((int)delta);
    ui_refresh_time_editor_modal();
}

static void time_editor_cancel_cb(lv_event_t *e)
{
    (void)e;
    ui_hide_active_modal();
}

static void time_editor_save_cb(lv_event_t *e)
{
    ARG_UNUSED(e);

    if (event_post_manual_time(&time_editor_draft) == 0) {
        ui_hide_active_modal();
    } else {
        LOG_WRN("Failed to queue manual time set");
    }
}

/* UI helpers */
static void init_styles(void)
{
    lv_style_init(&style_card);
    lv_style_set_bg_color(&style_card, color_hex(0x11161D));
    lv_style_set_bg_grad_color(&style_card, color_hex(0x090C10));
    lv_style_set_bg_grad_dir(&style_card, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&style_card, LV_OPA_COVER);
    lv_style_set_radius(&style_card, 18);
    lv_style_set_pad_all(&style_card, 12);
    lv_style_set_border_width(&style_card, 1);
    lv_style_set_border_color(&style_card, color_hex(0x28313B));
    lv_style_set_border_opa(&style_card, LV_OPA_60);
    lv_style_set_shadow_width(&style_card, 12);
    lv_style_set_shadow_ofs_y(&style_card, 6);
    lv_style_set_shadow_color(&style_card, color_hex(0x000000));
    lv_style_set_shadow_opa(&style_card, LV_OPA_20);

    lv_style_init(&style_title);
    lv_style_set_text_font(&style_title, &lv_font_montserrat_14);
    lv_style_set_text_color(&style_title, color_hex(0x97A5B5));

    lv_style_init(&style_muted);
    lv_style_set_text_font(&style_muted, &lv_font_montserrat_14);
    lv_style_set_text_color(&style_muted, color_hex(0xC8D0D9));
    lv_style_set_text_opa(&style_muted, LV_OPA_70);

    lv_style_init(&style_small);
    lv_style_set_text_font(&style_small, &lv_font_montserrat_12);
    lv_style_set_text_color(&style_small, color_hex(0xF2F5F8));
    lv_style_set_text_line_space(&style_small, 0);

    lv_style_init(&style_small_muted);
    lv_style_set_text_font(&style_small_muted, &lv_font_montserrat_12);
    lv_style_set_text_color(&style_small_muted, color_hex(0xC8D0D9));
    lv_style_set_text_opa(&style_small_muted, LV_OPA_70);
    lv_style_set_text_line_space(&style_small_muted, 0);
}

static void prepare_screen(lv_obj_t *screen, uint32_t top_color, uint32_t bottom_color)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, color_hex(top_color), 0);
    lv_obj_set_style_bg_grad_color(screen, color_hex(bottom_color), 0);
    lv_obj_set_style_bg_grad_dir(screen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_radius(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
}

static void add_backdrop_blob(lv_obj_t *parent, lv_coord_t size,
                              lv_coord_t x, lv_coord_t y,
                              uint32_t color, lv_opa_t opa)
{
    lv_obj_t *blob = lv_obj_create(parent);
    lv_obj_clear_flag(blob, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(blob, size, size);
    lv_obj_set_pos(blob, x, y);
    lv_obj_set_style_radius(blob, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(blob, color_hex(color), 0);
    lv_obj_set_style_bg_opa(blob, opa, 0);
    lv_obj_set_style_border_width(blob, 0, 0);
    lv_obj_set_style_shadow_width(blob, 0, 0);
}

static lv_obj_t *create_panel(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_add_style(panel, &style_card, 0);
    lv_obj_set_size(panel, w, h);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

static lv_obj_t *create_card(lv_obj_t *parent, const char *title, int w, int h)
{
    lv_obj_t *card = create_panel(parent, w, h);
    lv_obj_t *lbl = lv_label_create(card);
    lv_label_set_text(lbl, title);
    lv_obj_add_style(lbl, &style_title, 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 0, 0);
    return card;
}

static lv_obj_t *create_diagnostic_band(lv_obj_t *parent, const char *title,
                                        lv_coord_t y, lv_coord_t h,
                                        lv_obj_t **body_label_out)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;
    lv_coord_t body_top = 16;
    lv_obj_t *band = create_panel(parent, hor - (UI_SCREEN_SIDE_MARGIN * 2), h);
    lv_obj_t *title_label;
    lv_obj_t *body_label;

    lv_obj_align(band, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_pad_left(band, 10, 0);
    lv_obj_set_style_pad_right(band, 10, 0);
    lv_obj_set_style_pad_top(band, 6, 0);
    lv_obj_set_style_pad_bottom(band, 6, 0);

    title_label = lv_label_create(band);
    lv_label_set_text(title_label, title);
    lv_obj_add_style(title_label, &style_title, 0);
    lv_obj_align(title_label, LV_ALIGN_TOP_LEFT, 0, 0);

    body_label = lv_label_create(band);
    lv_obj_add_style(body_label, &style_small, 0);
    lv_obj_set_width(body_label, hor - (UI_SCREEN_SIDE_MARGIN * 2) - 20);
    lv_obj_set_height(body_label, h - body_top - 6);
    lv_label_set_long_mode(body_label, LV_LABEL_LONG_CLIP);
    lv_obj_align(body_label, LV_ALIGN_TOP_LEFT, 0, body_top);

    if (body_label_out != NULL) {
        *body_label_out = body_label;
    }

    return band;
}

static lv_obj_t *create_pill(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *pill = lv_obj_create(parent);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pill, w, h);
    lv_obj_set_style_radius(pill, 16, 0);
    lv_obj_set_style_bg_color(pill, color_hex(0x0F141A), 0);
    lv_obj_set_style_bg_grad_color(pill, color_hex(0x090C10), 0);
    lv_obj_set_style_bg_grad_dir(pill, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, color_hex(0x28313B), 0);
    lv_obj_set_style_pad_hor(pill, 12, 0);
    lv_obj_set_style_pad_ver(pill, 4, 0);
    lv_obj_set_style_shadow_width(pill, 8, 0);
    lv_obj_set_style_shadow_ofs_y(pill, 4, 0);
    lv_obj_set_style_shadow_color(pill, color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(pill, LV_OPA_20, 0);
    return pill;
}

static void style_arc_widget(lv_obj_t *arc, lv_coord_t size)
{
    lv_obj_set_size(arc, size, size);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(arc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 12, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, color_hex(0x24303A), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_70, LV_PART_MAIN);
}

static lv_obj_t *create_compass_tick(lv_obj_t *parent, lv_coord_t w, lv_coord_t h,
                                     lv_coord_t x, lv_coord_t y, lv_opa_t opa)
{
    lv_obj_t *tick = lv_obj_create(parent);
    lv_obj_clear_flag(tick, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(tick, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(tick, w, h);
    lv_obj_set_pos(tick, x, y);
    lv_obj_set_style_radius(tick, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(tick, color_hex(0xAAB6C2), 0);
    lv_obj_set_style_bg_opa(tick, opa, 0);
    lv_obj_set_style_border_width(tick, 0, 0);
    lv_obj_set_style_shadow_width(tick, 0, 0);
    return tick;
}

static void apply_theme(void)
{
    lv_color_t accent = get_accent_color();
    lv_color_t tint = get_tint_color();

    if (sensor_badge) {
        lv_obj_set_style_bg_color(sensor_badge, tint, 0);
        lv_obj_set_style_border_color(sensor_badge, accent, 0);
    }
    if (sensor_badge_label) {
        lv_obj_set_style_text_color(sensor_badge_label, accent, 0);
    }
    if (sensor_card_env) {
        lv_obj_set_style_border_color(sensor_card_env, accent, 0);
        lv_obj_set_style_shadow_color(sensor_card_env, accent, 0);
    }
    if (sensor_card_motion) {
        lv_obj_set_style_border_color(sensor_card_motion, accent, 0);
    }
    if (datetime_pill) {
        lv_obj_set_style_bg_color(datetime_pill, tint, 0);
        lv_obj_set_style_border_color(datetime_pill, accent, 0);
    }
    if (clock_panel) {
        lv_obj_set_style_border_color(clock_panel, accent, 0);
    }
    if (calendar_panel) {
        lv_obj_set_style_bg_color(calendar_panel, tint, 0);
        lv_obj_set_style_bg_grad_color(calendar_panel, color_hex(0x0A0D11), 0);
        lv_obj_set_style_border_color(calendar_panel, accent, 0);
    }
    if (compass_dial) {
        lv_obj_set_style_border_color(compass_dial, accent, 0);
    }
    if (compass_ring) {
        lv_obj_set_style_border_color(compass_ring, accent, 0);
        lv_obj_set_style_bg_color(compass_ring, tint, 0);
    }
    if (compass_needle_north) {
        lv_obj_set_style_line_color(compass_needle_north, accent, 0);
    }
    if (compass_center_dot) {
        lv_obj_set_style_border_color(compass_center_dot, accent, 0);
        lv_obj_set_style_bg_color(compass_center_dot, tint, 0);
    }
    if (pedometer_panel) {
        lv_obj_set_style_border_color(pedometer_panel, accent, 0);
    }
    if (goal_pill) {
        lv_obj_set_style_bg_color(goal_pill, tint, 0);
        lv_obj_set_style_bg_grad_color(goal_pill, color_hex(0x0A0D11), 0);
        lv_obj_set_style_border_color(goal_pill, accent, 0);
    }
    if (diagnostic_badge) {
        lv_obj_set_style_bg_color(diagnostic_badge, tint, 0);
        lv_obj_set_style_border_color(diagnostic_badge, accent, 0);
    }
    if (diagnostic_badge_label) {
        lv_obj_set_style_text_color(diagnostic_badge_label, accent, 0);
    }
    if (diagnostic_card_conn_time) {
        lv_obj_set_style_border_color(diagnostic_card_conn_time, accent, 0);
        lv_obj_set_style_shadow_color(diagnostic_card_conn_time, accent, 0);
    }
    if (diagnostic_card_storage_power) {
        lv_obj_set_style_border_color(diagnostic_card_storage_power, accent, 0);
    }
    if (diagnostic_card_sensors) {
        lv_obj_set_style_border_color(diagnostic_card_sensors, accent, 0);
    }
    if (diagnostic_card_activity) {
        lv_obj_set_style_border_color(diagnostic_card_activity, accent, 0);
    }
    if (status_modal) {
        lv_obj_set_style_border_color(status_modal, accent, 0);
        lv_obj_set_style_shadow_color(status_modal, accent, 0);
    }
    if (status_title) {
        lv_obj_set_style_text_color(status_title, accent, 0);
    }
    if (time_editor_modal) {
        lv_obj_set_style_border_color(time_editor_modal, accent, 0);
        lv_obj_set_style_shadow_color(time_editor_modal, accent, 0);
    }
    if (label_temp_val) {
        lv_obj_set_style_text_color(label_temp_val, accent, 0);
    }
    if (bar_hum) {
        lv_obj_set_style_bg_color(bar_hum, accent, LV_PART_INDICATOR);
    }
    if (label_datetime_small) {
        lv_obj_set_style_text_color(label_datetime_small, accent, 0);
    }
    if (arc_seconds) {
        lv_obj_set_style_arc_color(arc_seconds, accent, LV_PART_INDICATOR);
    }
    if (label_date) {
        lv_obj_set_style_text_color(label_date, accent, 0);
    }
    if (label_heading) {
        lv_obj_set_style_text_color(label_heading, accent, 0);
    }
    if (compass_mark_n) {
        lv_obj_set_style_text_color(compass_mark_n, accent, 0);
    }
    if (compass_mark_e) {
        lv_obj_set_style_text_color(compass_mark_e, color_hex(0x91A0AF), 0);
    }
    if (compass_mark_s) {
        lv_obj_set_style_text_color(compass_mark_s, color_hex(0x91A0AF), 0);
    }
    if (compass_mark_w) {
        lv_obj_set_style_text_color(compass_mark_w, color_hex(0x91A0AF), 0);
    }
    if (arc_steps) {
        lv_obj_set_style_arc_color(arc_steps, accent, LV_PART_INDICATOR);
    }
    if (label_step_goal) {
        lv_obj_set_style_text_color(label_step_goal, accent, 0);
    }

    ui_refresh_time_editor_modal();
}

bool ui_touch_edge_navigation_allowed(void)
{
    if (g_ui.active_modal != UI_MODAL_NONE) {
        return false;
    }

    if (sleep_overlay != NULL && !lv_obj_has_flag(sleep_overlay, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }

    return true;
}

/* Build the sensor screen. */
static void build_sensor_screen(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;

    screen_sensors = lv_obj_create(NULL);
    prepare_screen(screen_sensors, 0x07121B, 0x020508);
    add_backdrop_blob(screen_sensors, 170, -60, -55, 0x143240, LV_OPA_50);
    add_backdrop_blob(screen_sensors, 150, 225, 140, 0x0D2432, LV_OPA_40);

    sensor_badge = NULL;
    sensor_badge_label = NULL;

    sensor_card_env = create_card(screen_sensors, "ENVIRONMENT", hor - 24, 78);
    lv_obj_align(sensor_card_env, LV_ALIGN_TOP_MID, 0, UI_TOP_CONTENT_Y);

    label_temp_val = lv_label_create(sensor_card_env);
    lv_label_set_text(label_temp_val, "--.- C");
    lv_obj_set_style_text_font(label_temp_val, &lv_font_montserrat_28, 0);
    lv_obj_align(label_temp_val, LV_ALIGN_TOP_LEFT, 0, 14);

    label_hum_val = lv_label_create(sensor_card_env);
    lv_label_set_text(label_hum_val, "HUM  --%");
    lv_obj_add_style(label_hum_val, &style_small, 0);
    lv_obj_align(label_hum_val, LV_ALIGN_TOP_RIGHT, 0, 18);

    bar_hum = lv_bar_create(sensor_card_env);
    lv_obj_set_size(bar_hum, 106, 8);
    lv_obj_align(bar_hum, LV_ALIGN_RIGHT_MID, 0, 8);
    lv_bar_set_range(bar_hum, 0, 100);
    lv_bar_set_value(bar_hum, 50, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_hum, color_hex(0x31414C), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar_hum, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar_hum, 6, LV_PART_MAIN);
    lv_obj_set_style_radius(bar_hum, 6, LV_PART_INDICATOR);

    label_press_val = lv_label_create(sensor_card_env);
    lv_label_set_text(label_press_val, "PRESSURE  ---- hPa");
    lv_obj_add_style(label_press_val, &style_small_muted, 0);
    lv_obj_align(label_press_val, LV_ALIGN_BOTTOM_LEFT, 0, -1);

    sensor_card_motion = create_card(screen_sensors, "MOTION", hor - 24, 62);
    lv_obj_align(sensor_card_motion, LV_ALIGN_TOP_MID, 0, UI_TOP_CONTENT_Y + 78 + UI_CARD_GAP_Y);

    label_accel_val = lv_label_create(sensor_card_motion);
    lv_label_set_text(label_accel_val, "ACC  --   --   --");
    lv_obj_add_style(label_accel_val, &style_small, 0);
    lv_obj_align(label_accel_val, LV_ALIGN_TOP_LEFT, 0, 18);

    label_gyro_val = lv_label_create(sensor_card_motion);
    lv_label_set_text(label_gyro_val, "GYR  --   --   --");
    lv_obj_add_style(label_gyro_val, &style_small_muted, 0);
    lv_obj_align(label_gyro_val, LV_ALIGN_TOP_LEFT, 0, 34);

    label_mag_val = lv_label_create(sensor_card_motion);
    lv_label_set_text(label_mag_val, "MAG  --   --   --");
    lv_obj_add_style(label_mag_val, &style_small_muted, 0);
    lv_obj_align(label_mag_val, LV_ALIGN_TOP_LEFT, 0, 50);

    datetime_pill = create_pill(screen_sensors, hor - 24, 26);
    lv_obj_align(datetime_pill, LV_ALIGN_BOTTOM_MID, 0, UI_BOTTOM_PILL_Y);

    label_datetime_small = lv_label_create(datetime_pill);
    lv_label_set_text(label_datetime_small, "--/--/----  --:--:--");
    lv_obj_set_style_text_font(label_datetime_small, &lv_font_montserrat_14, 0);
    lv_obj_align(label_datetime_small, LV_ALIGN_CENTER, 0, 0);
}

/* Build the clock screen. */
static void build_clock_screen(void)
{
    screen_clock = lv_obj_create(NULL);
    prepare_screen(screen_clock, 0x140A18, 0x040507);
    add_backdrop_blob(screen_clock, 165, 210, -55, 0x382148, LV_OPA_40);
    add_backdrop_blob(screen_clock, 140, -45, 165, 0x33220E, LV_OPA_30);

    arc_seconds = lv_arc_create(screen_clock);
    style_arc_widget(arc_seconds, 188);
    lv_arc_set_range(arc_seconds, 0, 60);
    lv_arc_set_value(arc_seconds, 0);
    lv_obj_align(arc_seconds, LV_ALIGN_CENTER, 0, 8);

    clock_panel = create_panel(screen_clock, 176, 92);
    lv_obj_align(clock_panel, LV_ALIGN_CENTER, 0, 8);

    label_big_time = lv_label_create(clock_panel);
    lv_label_set_text(label_big_time, "--:--:--");
    lv_obj_set_style_text_font(label_big_time, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(label_big_time, color_hex(0xFFFFFF), 0);
    lv_obj_align(label_big_time, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_add_flag(clock_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(clock_panel, touch_toggle_calendar_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(clock_panel, touch_open_time_editor_cb, LV_EVENT_LONG_PRESSED, NULL);

    label_date = lv_label_create(clock_panel);
    lv_label_set_text(label_date, "--/--/----");
    lv_obj_set_style_text_font(label_date, &lv_font_montserrat_14, 0);
    lv_obj_align(label_date, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_clear_flag(label_date, LV_OBJ_FLAG_CLICKABLE);

    calendar_panel = create_panel(screen_clock, 212, 104);
    lv_obj_align(calendar_panel, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_flag(calendar_panel, LV_OBJ_FLAG_HIDDEN);

    calendar = lv_calendar_create(calendar_panel);
    lv_obj_set_size(calendar, 188, 82);
    lv_obj_align(calendar, LV_ALIGN_CENTER, 0, 6);
    lv_calendar_set_today_date(calendar, 1970, 1, 1);
    lv_calendar_set_showed_date(calendar, 1970, 1);
}

static lv_obj_t *create_editor_button(lv_obj_t *parent,
                                      lv_coord_t w,
                                      lv_coord_t h,
                                      const char *text,
                                      lv_event_cb_t cb,
                                      void *user_data)
{
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_t *label = lv_label_create(button);

    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_bg_color(button, color_hex(0x0F141A), 0);
    lv_obj_set_style_bg_grad_color(button, color_hex(0x090C10), 0);
    lv_obj_set_style_bg_grad_dir(button, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, color_hex(0x28313B), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user_data);

    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

    return button;
}

static lv_obj_t *create_editor_row(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *row = lv_obj_create(parent);

    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(row, w, h);
    lv_obj_set_style_bg_opa(row, LV_OPA_0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    return row;
}

/* Build the compass screen. */
static void build_compass_screen(void)
{
    screen_compass = lv_obj_create(NULL);
    prepare_screen(screen_compass, 0x07150E, 0x030607);
    add_backdrop_blob(screen_compass, 160, -60, -50, 0x16332A, LV_OPA_40);
    add_backdrop_blob(screen_compass, 140, 235, 150, 0x0E2430, LV_OPA_30);

    compass_dial = lv_obj_create(screen_compass);
    lv_obj_clear_flag(compass_dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(compass_dial, 176, 176);
    lv_obj_align(compass_dial, LV_ALIGN_CENTER, 0, 8);
    lv_obj_set_style_radius(compass_dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(compass_dial, color_hex(0x0E1319), 0);
    lv_obj_set_style_bg_grad_color(compass_dial, color_hex(0x05080B), 0);
    lv_obj_set_style_bg_grad_dir(compass_dial, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(compass_dial, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(compass_dial, 2, 0);
    lv_obj_set_style_border_color(compass_dial, color_hex(0x31404C), 0);
    lv_obj_set_style_pad_all(compass_dial, 0, 0);
    lv_obj_set_style_shadow_width(compass_dial, 0, 0);

    compass_ring = lv_obj_create(compass_dial);
    lv_obj_clear_flag(compass_ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(compass_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(compass_ring, 142, 142);
    lv_obj_align(compass_ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(compass_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(compass_ring, color_hex(0x111922), 0);
    lv_obj_set_style_bg_opa(compass_ring, LV_OPA_30, 0);
    lv_obj_set_style_border_width(compass_ring, 1, 0);
    lv_obj_set_style_border_color(compass_ring, color_hex(0x2D3842), 0);
    lv_obj_set_style_shadow_width(compass_ring, 0, 0);

    create_compass_tick(compass_dial, 4, 18, 86, 10, LV_OPA_70);
    create_compass_tick(compass_dial, 18, 4, 148, 86, LV_OPA_70);
    create_compass_tick(compass_dial, 4, 18, 86, 148, LV_OPA_70);
    create_compass_tick(compass_dial, 18, 4, 10, 86, LV_OPA_70);
    create_compass_tick(compass_dial, 6, 6, 129, 29, LV_OPA_50);
    create_compass_tick(compass_dial, 6, 6, 129, 141, LV_OPA_50);
    create_compass_tick(compass_dial, 6, 6, 41, 29, LV_OPA_50);
    create_compass_tick(compass_dial, 6, 6, 41, 141, LV_OPA_50);

    compass_mark_n = lv_label_create(compass_dial);
    lv_label_set_text(compass_mark_n, "N");
    lv_obj_set_style_text_font(compass_mark_n, &lv_font_montserrat_16, 0);
    lv_obj_align(compass_mark_n, LV_ALIGN_TOP_MID, 0, 24);

    compass_mark_e = lv_label_create(compass_dial);
    lv_label_set_text(compass_mark_e, "E");
    lv_obj_set_style_text_font(compass_mark_e, &lv_font_montserrat_14, 0);
    lv_obj_align(compass_mark_e, LV_ALIGN_RIGHT_MID, -24, 0);

    compass_mark_s = lv_label_create(compass_dial);
    lv_label_set_text(compass_mark_s, "S");
    lv_obj_set_style_text_font(compass_mark_s, &lv_font_montserrat_14, 0);
    lv_obj_align(compass_mark_s, LV_ALIGN_BOTTOM_MID, 0, -22);

    compass_mark_w = lv_label_create(compass_dial);
    lv_label_set_text(compass_mark_w, "W");
    lv_obj_set_style_text_font(compass_mark_w, &lv_font_montserrat_14, 0);
    lv_obj_align(compass_mark_w, LV_ALIGN_LEFT_MID, 24, 0);

    compass_needle_north = lv_line_create(compass_dial);
    lv_obj_clear_flag(compass_needle_north, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(compass_needle_north, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(compass_needle_north, 176, 176);
    lv_obj_align(compass_needle_north, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_line_width(compass_needle_north, 5, 0);
    lv_obj_set_style_line_color(compass_needle_north, color_hex(0x64D8FF), 0);
    lv_obj_set_style_line_rounded(compass_needle_north, true, 0);
    compass_needle_north_points[0].x = 88;
    compass_needle_north_points[0].y = 88;
    compass_needle_north_points[1].x = 88;
    compass_needle_north_points[1].y = 28;
    lv_line_set_points(compass_needle_north, compass_needle_north_points, 2);

    compass_needle_south = lv_line_create(compass_dial);
    lv_obj_clear_flag(compass_needle_south, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(compass_needle_south, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(compass_needle_south, 176, 176);
    lv_obj_align(compass_needle_south, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_line_width(compass_needle_south, 3, 0);
    lv_obj_set_style_line_color(compass_needle_south, color_hex(0xC9D2DB), 0);
    lv_obj_set_style_line_rounded(compass_needle_south, true, 0);
    compass_needle_south_points[0].x = 88;
    compass_needle_south_points[0].y = 88;
    compass_needle_south_points[1].x = 88;
    compass_needle_south_points[1].y = 114;
    lv_line_set_points(compass_needle_south, compass_needle_south_points, 2);

    compass_center_dot = lv_obj_create(compass_dial);
    lv_obj_clear_flag(compass_center_dot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(compass_center_dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(compass_center_dot, 16, 16);
    lv_obj_align(compass_center_dot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(compass_center_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(compass_center_dot, color_hex(0x10161E), 0);
    lv_obj_set_style_bg_opa(compass_center_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(compass_center_dot, 2, 0);
    lv_obj_set_style_border_color(compass_center_dot, color_hex(0x64D8FF), 0);
    lv_obj_set_style_shadow_width(compass_center_dot, 0, 0);

    label_heading = lv_label_create(screen_compass);
    lv_label_set_text(label_heading, "000\xC2\xB0");
    lv_obj_set_style_text_font(label_heading, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(label_heading, get_accent_color(), 0);
    lv_obj_align(label_heading, LV_ALIGN_BOTTOM_RIGHT, -14, -12);

}

/* Build the pedometer screen. */
static void build_pedometer_screen(void)
{
    screen_pedometer = lv_obj_create(NULL);
    prepare_screen(screen_pedometer, 0x171008, 0x040506);
    add_backdrop_blob(screen_pedometer, 160, -55, -40, 0x35240F, LV_OPA_40);
    add_backdrop_blob(screen_pedometer, 145, 230, 145, 0x2A1620, LV_OPA_30);

    arc_steps = lv_arc_create(screen_pedometer);
    style_arc_widget(arc_steps, 188);
    lv_arc_set_range(arc_steps, 0, 10000);
    lv_arc_set_value(arc_steps, 0);
    lv_obj_align(arc_steps, LV_ALIGN_CENTER, 0, 6);

    pedometer_panel = create_panel(screen_pedometer, 160, 96);
    lv_obj_align(pedometer_panel, LV_ALIGN_CENTER, 0, 6);

    lv_obj_t *today = lv_label_create(pedometer_panel);
    lv_label_set_text(today, "TODAY");
    lv_obj_add_style(today, &style_title, 0);
    lv_obj_align(today, LV_ALIGN_TOP_MID, 0, 8);

    label_step_count = lv_label_create(pedometer_panel);
    lv_label_set_text(label_step_count, "0");
    lv_obj_set_style_text_font(label_step_count, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(label_step_count, color_hex(0xFFFFFF), 0);
    lv_obj_align(label_step_count, LV_ALIGN_CENTER, 0, -4);

    goal_pill = create_pill(screen_pedometer, 208, 28);
    lv_obj_align(goal_pill, LV_ALIGN_BOTTOM_MID, 0, -10);

    label_step_goal = lv_label_create(goal_pill);
    lv_label_set_text(label_step_goal, "0 / 10000 steps");
    lv_obj_set_style_text_font(label_step_goal, &lv_font_montserrat_14, 0);
    lv_obj_align(label_step_goal, LV_ALIGN_CENTER, 0, 0);
}

static void build_diagnostic_screen(void)
{
    screen_diagnostics = lv_obj_create(NULL);
    prepare_screen(screen_diagnostics, 0x0B1017, 0x040608);
    add_backdrop_blob(screen_diagnostics, 160, -56, -48, 0x18303B, LV_OPA_40);
    add_backdrop_blob(screen_diagnostics, 145, 226, 148, 0x1E1528, LV_OPA_30);

    diagnostic_badge = NULL;
    diagnostic_badge_label = NULL;

    diagnostic_card_conn_time = create_diagnostic_band(screen_diagnostics,
                                                       "CONNECTIVITY / TIME",
                                                       UI_DIAGNOSTIC_CARD_Y,
                                                       UI_DIAGNOSTIC_CARD_H,
                                                       &diagnostic_label_conn_time);
    lv_label_set_text(diagnostic_label_conn_time, "BLE Connected | Sync No");

    diagnostic_card_storage_power = create_diagnostic_band(screen_diagnostics,
                                                           "STORAGE / POWER",
                                                           UI_DIAGNOSTIC_CARD_Y +
                                                               UI_DIAGNOSTIC_CARD_H +
                                                               UI_DIAGNOSTIC_CARD_GAP,
                                                           UI_DIAGNOSTIC_CARD_H,
                                                           &diagnostic_label_storage_power);
    lv_label_set_text(diagnostic_label_storage_power, "Storage Defaults | Schema 2");

    diagnostic_card_sensors = create_diagnostic_band(screen_diagnostics,
                                                     "SENSORS",
                                                     UI_DIAGNOSTIC_CARD_Y +
                                                         ((UI_DIAGNOSTIC_CARD_H +
                                                           UI_DIAGNOSTIC_CARD_GAP) * 2),
                                                     UI_DIAGNOSTIC_CARD_H,
                                                     &diagnostic_label_sensors);
    lv_label_set_text(diagnostic_label_sensors, "Ready Env Press Motion Mag");

    diagnostic_card_activity = create_diagnostic_band(screen_diagnostics,
                                                      "ACTIVITY",
                                                      UI_DIAGNOSTIC_CARD_Y +
                                                          ((UI_DIAGNOSTIC_CARD_H +
                                                            UI_DIAGNOSTIC_CARD_GAP) * 3),
                                                      UI_DIAGNOSTIC_CARD_H,
                                                      &diagnostic_label_activity);
    lv_label_set_text(diagnostic_label_activity, "Steps 0 | Day 0");
}

/* Build the status popup. */
static void build_status_modal(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;
    lv_coord_t ver = disp ? lv_disp_get_ver_res(disp) : 240;

    status_backdrop = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(status_backdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_backdrop, hor, ver);
    lv_obj_set_pos(status_backdrop, 0, 0);
    lv_obj_set_style_radius(status_backdrop, 0, 0);
    lv_obj_set_style_border_width(status_backdrop, 0, 0);
    lv_obj_set_style_bg_color(status_backdrop, color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(status_backdrop, LV_OPA_40, 0);
    lv_obj_add_flag(status_backdrop, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(status_backdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(status_backdrop, touch_close_active_modal_cb, LV_EVENT_CLICKED, NULL);

    status_modal = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(status_modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_modal, 236, 182);
    lv_obj_align(status_modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(status_modal, 20, 0);
    lv_obj_set_style_bg_color(status_modal, color_hex(0x12171E), 0);
    lv_obj_set_style_bg_grad_color(status_modal, color_hex(0x080A0E), 0);
    lv_obj_set_style_bg_grad_dir(status_modal, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(status_modal, 2, 0);
    lv_obj_set_style_shadow_width(status_modal, 16, 0);
    lv_obj_set_style_shadow_ofs_y(status_modal, 8, 0);
    lv_obj_set_style_shadow_opa(status_modal, LV_OPA_30, 0);
    lv_obj_add_flag(status_modal, LV_OBJ_FLAG_HIDDEN);

    status_title = lv_label_create(status_modal);
    lv_label_set_text(status_title, "SYSTEM STATUS");
    lv_obj_set_style_text_font(status_title, &lv_font_montserrat_16, 0);
    lv_obj_align(status_title, LV_ALIGN_TOP_LEFT, 14, 12);

    status_label = lv_label_create(status_modal);
    lv_label_set_text(status_label, "BLE: Waiting...\nUptime: 0s\nTheme: Cyan");
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(status_label, color_hex(0xF2F5F8), 0);
    lv_obj_set_width(status_label, 208);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_WRAP);
    lv_obj_align(status_label, LV_ALIGN_TOP_LEFT, 14, 40);

    lv_obj_t *hint = lv_label_create(status_modal);
    lv_label_set_text(hint, "tap anywhere to close");
    lv_obj_add_style(hint, &style_muted, 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -10);
}

static void build_time_editor_modal(void)
{
    static const char *field_names[TIME_EDITOR_FIELD_COUNT] = {
        "Year", "Month", "Day", "Hour", "Minute",
    };
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;
    lv_coord_t ver = disp ? lv_disp_get_ver_res(disp) : 240;
    uint32_t idx;

    time_editor_backdrop = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(time_editor_backdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(time_editor_backdrop, hor, ver);
    lv_obj_set_pos(time_editor_backdrop, 0, 0);
    lv_obj_set_style_radius(time_editor_backdrop, 0, 0);
    lv_obj_set_style_border_width(time_editor_backdrop, 0, 0);
    lv_obj_set_style_bg_color(time_editor_backdrop, color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(time_editor_backdrop, LV_OPA_50, 0);
    lv_obj_add_flag(time_editor_backdrop, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(time_editor_backdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(time_editor_backdrop,
                        touch_close_active_modal_cb,
                        LV_EVENT_CLICKED,
                        NULL);

    lv_obj_t *fields_row_top;
    lv_obj_t *fields_row_bottom;
    lv_obj_t *actions_row;

    time_editor_modal = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(time_editor_modal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(time_editor_modal, 258, 224);
    lv_obj_align(time_editor_modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(time_editor_modal, 20, 0);
    lv_obj_set_style_bg_color(time_editor_modal, color_hex(0x12171E), 0);
    lv_obj_set_style_bg_grad_color(time_editor_modal, color_hex(0x080A0E), 0);
    lv_obj_set_style_bg_grad_dir(time_editor_modal, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(time_editor_modal, 2, 0);
    lv_obj_set_style_shadow_width(time_editor_modal, 16, 0);
    lv_obj_set_style_shadow_ofs_y(time_editor_modal, 8, 0);
    lv_obj_set_style_shadow_opa(time_editor_modal, LV_OPA_30, 0);
    lv_obj_add_flag(time_editor_modal, LV_OBJ_FLAG_HIDDEN);

    time_editor_title_label = lv_label_create(time_editor_modal);
    lv_label_set_text(time_editor_title_label, "SET DATE / TIME");
    lv_obj_set_style_text_font(time_editor_title_label, &lv_font_montserrat_16, 0);
    lv_obj_align(time_editor_title_label, LV_ALIGN_TOP_MID, 0, 12);

    time_editor_selected_label = lv_label_create(time_editor_modal);
    lv_label_set_text(time_editor_selected_label, "Selected: Year");
    lv_obj_add_style(time_editor_selected_label, &style_small_muted, 0);
    lv_obj_align(time_editor_selected_label, LV_ALIGN_TOP_MID, 0, 32);

    time_editor_preview_date_label = lv_label_create(time_editor_modal);
    lv_label_set_text(time_editor_preview_date_label, "2024-01-01");
    lv_obj_set_style_text_font(time_editor_preview_date_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(time_editor_preview_date_label, color_hex(0xF2F5F8), 0);
    lv_obj_align(time_editor_preview_date_label, LV_ALIGN_TOP_MID, 0, 56);

    time_editor_preview_time_label = lv_label_create(time_editor_modal);
    lv_label_set_text(time_editor_preview_time_label, "00:00");
    lv_obj_set_style_text_font(time_editor_preview_time_label, &lv_font_montserrat_28, 0);
    lv_obj_align(time_editor_preview_time_label, LV_ALIGN_TOP_MID, 0, 78);

    fields_row_top = create_editor_row(time_editor_modal, 228, 26);
    lv_obj_align(fields_row_top, LV_ALIGN_TOP_MID, 0, 120);

    fields_row_bottom = create_editor_row(time_editor_modal, 228, 26);
    lv_obj_align(fields_row_bottom, LV_ALIGN_TOP_MID, 0, 152);

    actions_row = create_editor_row(time_editor_modal, 228, 28);
    lv_obj_align(actions_row, LV_ALIGN_TOP_MID, 0, 186);

    for (idx = 0U; idx < 3U; idx++) {
        time_editor_field_buttons[idx] = create_editor_button(fields_row_top,
                                                              68, 24,
                                                              field_names[idx],
                                                              time_editor_select_field_cb,
                                                              (void *)(uintptr_t)idx);
        time_editor_field_labels[idx] = lv_obj_get_child(time_editor_field_buttons[idx], 0);
    }
    for (idx = 3U; idx < TIME_EDITOR_FIELD_COUNT; idx++) {
        time_editor_field_buttons[idx] = create_editor_button(fields_row_bottom,
                                                              100, 24,
                                                              field_names[idx],
                                                              time_editor_select_field_cb,
                                                              (void *)(uintptr_t)idx);
        time_editor_field_labels[idx] = lv_obj_get_child(time_editor_field_buttons[idx], 0);
    }

    lv_obj_align(time_editor_field_buttons[TIME_EDITOR_FIELD_YEAR],
                 LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(time_editor_field_buttons[TIME_EDITOR_FIELD_MONTH],
                 LV_ALIGN_CENTER, 0, 0);
    lv_obj_align(time_editor_field_buttons[TIME_EDITOR_FIELD_DAY],
                 LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_align(time_editor_field_buttons[TIME_EDITOR_FIELD_HOUR],
                 LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_align(time_editor_field_buttons[TIME_EDITOR_FIELD_MINUTE],
                 LV_ALIGN_RIGHT_MID, -10, 0);

    time_editor_minus_button = create_editor_button(actions_row,
                                                    36, 26, "-",
                                                    time_editor_adjust_cb,
                                                    (void *)(intptr_t)-1);
    time_editor_plus_button = create_editor_button(actions_row,
                                                   36, 26, "+",
                                                   time_editor_adjust_cb,
                                                   (void *)(intptr_t)1);
    time_editor_cancel_button = create_editor_button(actions_row,
                                                     64, 26, "Cancel",
                                                     time_editor_cancel_cb,
                                                     NULL);
    time_editor_save_button = create_editor_button(actions_row,
                                                   64, 26, "Save",
                                                   time_editor_save_cb,
                                                   NULL);

    lv_obj_align(time_editor_minus_button, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(time_editor_plus_button, LV_ALIGN_LEFT_MID, 42, 0);
    lv_obj_align(time_editor_cancel_button, LV_ALIGN_LEFT_MID, 88, 0);
    lv_obj_align(time_editor_save_button, LV_ALIGN_RIGHT_MID, 0, 0);

    ui_refresh_time_editor_modal();
}

/* Build the dim overlay. */
static void build_overlay(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;
    lv_coord_t ver = disp ? lv_disp_get_ver_res(disp) : 240;

    overlay_layer = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(overlay_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(overlay_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(overlay_layer, hor, ver);
    lv_obj_set_style_bg_color(overlay_layer, color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay_layer, LV_OPA_0, 0);
    lv_obj_set_style_border_width(overlay_layer, 0, 0);
    lv_obj_set_style_radius(overlay_layer, 0, 0);
    lv_obj_set_pos(overlay_layer, 0, 0);
}

/* Build the sleep overlay. */
static void build_sleep_overlay(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t hor = disp ? lv_disp_get_hor_res(disp) : 320;
    lv_coord_t ver = disp ? lv_disp_get_ver_res(disp) : 240;

    sleep_overlay = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(sleep_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(sleep_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(sleep_overlay, hor, ver);
    lv_obj_set_style_bg_color(sleep_overlay, color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(sleep_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sleep_overlay, 0, 0);
    lv_obj_set_style_radius(sleep_overlay, 0, 0);
    lv_obj_set_pos(sleep_overlay, 0, 0);
    lv_obj_add_flag(sleep_overlay, LV_OBJ_FLAG_HIDDEN);
}

/* Initialize the UI. */
void ui_init(void)
{
    /* Restore persisted theme (defaults to 0 if never saved). */
    uint8_t saved_theme = storage_load_theme();

    if (saved_theme < THEME_COUNT) {
        theme_index = saved_theme;
    }
#undef theme_index
    g_ui.system_status.theme_index = g_ui.theme_index;
#define theme_index g_ui.theme_index

    init_styles();
    build_sensor_screen();
    build_clock_screen();
    build_compass_screen();
    build_pedometer_screen();
    build_diagnostic_screen();
    build_status_modal();
    build_time_editor_modal();
    build_overlay();
    build_sleep_overlay();

    apply_theme();

    lv_scr_load(screen_sensors);
    current_screen_idx = 0;
}

/* Switch to the next screen. */
void ui_switch_screen(void)
{
    static lv_obj_t *screens[5];

    screens[0] = screen_sensors;
    screens[1] = screen_clock;
    screens[2] = screen_compass;
    screens[3] = screen_pedometer;
    screens[4] = screen_diagnostics;

    ui_close_calendar_panel();
    current_screen_idx = (current_screen_idx + 1) % 5;
    lv_scr_load(screens[current_screen_idx]);
}

void ui_prev_screen(void)
{
    static lv_obj_t *screens[5];

    screens[0] = screen_sensors;
    screens[1] = screen_clock;
    screens[2] = screen_compass;
    screens[3] = screen_pedometer;
    screens[4] = screen_diagnostics;

    ui_close_calendar_panel();
    current_screen_idx = (current_screen_idx + 4) % 5;
    lv_scr_load(screens[current_screen_idx]);
}

/* Cycle the accent theme. */
void ui_cycle_theme_color(void)
{
    theme_index = (theme_index + 1U) % THEME_COUNT;
    storage_save_theme(theme_index);
#undef theme_index
    g_ui.system_status.theme_index = g_ui.theme_index;
#define theme_index g_ui.theme_index
    apply_theme();
    if (status_modal != NULL && !lv_obj_has_flag(status_modal, LV_OBJ_FLAG_HIDDEN)) {
        ui_refresh_status_text();
    }
}

/* Toggle the dim overlay. */
void ui_toggle_brightness(void)
{
    dark_overlay_enabled = !dark_overlay_enabled;
    if (overlay_layer == NULL) {
        return;
    }
    lv_obj_set_style_bg_opa(overlay_layer,
                            dark_overlay_enabled ? 140 : LV_OPA_0, 0);
}

void ui_show_sleep_overlay(void)
{
    if (sleep_overlay == NULL) {
        return;
    }

    if (status_modal && !lv_obj_has_flag(status_modal, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(status_modal, LV_OBJ_FLAG_HIDDEN);
    }
    if (status_backdrop && !lv_obj_has_flag(status_backdrop, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(status_backdrop, LV_OBJ_FLAG_HIDDEN);
    }
    ui_hide_active_modal();

    lv_obj_move_foreground(sleep_overlay);
    lv_obj_clear_flag(sleep_overlay, LV_OBJ_FLAG_HIDDEN);
}

void ui_hide_sleep_overlay(void)
{
    if (sleep_overlay == NULL) {
        return;
    }

    lv_obj_add_flag(sleep_overlay, LV_OBJ_FLAG_HIDDEN);
}

#undef theme_index
#undef dark_overlay_enabled
#undef ble_connected
#undef uptime_seconds
#undef screen_sensors
#undef screen_clock
#undef screen_compass
#undef screen_pedometer
#undef screen_diagnostics
#undef overlay_layer
#undef status_backdrop
#undef status_modal
#undef sleep_overlay
#undef status_title
#undef status_label
#undef sensor_card_env
#undef sensor_card_motion
#undef sensor_badge
#undef sensor_badge_label
#undef datetime_pill
#undef clock_panel
#undef calendar_panel
#undef compass_dial
#undef compass_ring
#undef compass_needle_north
#undef compass_needle_south
#undef compass_center_dot
#undef compass_mark_n
#undef compass_mark_e
#undef compass_mark_s
#undef compass_mark_w
#undef pedometer_panel
#undef goal_pill
#undef diagnostic_badge
#undef diagnostic_badge_label
#undef diagnostic_card_conn_time
#undef diagnostic_card_storage_power
#undef diagnostic_card_sensors
#undef diagnostic_card_activity
#undef diagnostic_label_conn_time
#undef diagnostic_label_storage_power
#undef diagnostic_label_sensors
#undef diagnostic_label_activity
#undef label_temp_val
#undef label_hum_val
#undef bar_hum
#undef label_press_val
#undef label_accel_val
#undef label_gyro_val
#undef label_mag_val
#undef label_datetime_small
#undef arc_seconds
#undef label_big_time
#undef label_date
#undef calendar
#undef label_heading
#undef arc_steps
#undef label_step_count
#undef label_step_goal
#undef datetime_text
#undef date_text
#undef status_text
#undef diagnostic_conn_time_text
#undef diagnostic_storage_power_text
#undef diagnostic_sensors_text
#undef diagnostic_activity_text
#undef compass_needle_north_points
#undef compass_needle_south_points
