/*
 * UI status helpers and popup updates.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui/ui_internal.h"

#include <stdio.h>
#include <string.h>

#include "time/time_utils.h"

static const char *time_source_name(enum time_source source);
static const char *rtc_health_name(enum rtc_health health);
static const char *storage_state_name(enum storage_migration_state state);
static const char *storage_state_compact_name(enum storage_migration_state state);
static const char *power_state_name(enum power_state state);
static void append_sensor_name(char *buf, size_t size, bool *first, const char *name);
static void format_sensor_mask(uint8_t mask, char *buf, size_t size);
static void format_sensor_mask_inline(uint8_t mask, char *buf, size_t size);
static void format_last_sync(uint32_t last_sync_utc, int16_t utc_offset_min,
                             char *buf, size_t size);
static void format_last_sync_compact(uint32_t last_sync_utc, int16_t utc_offset_min,
                                     char *buf, size_t size);
static void ui_render_status_modal(void);
static void ui_render_diagnostic_screen(void);

void ui_close_calendar_panel(void)
{
    if (g_ui.calendar_panel != NULL &&
        !lv_obj_has_flag(g_ui.calendar_panel, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(g_ui.calendar_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

void ui_toggle_calendar_panel(void)
{
    if (g_ui.calendar_panel == NULL) {
        return;
    }

    if (lv_obj_has_flag(g_ui.calendar_panel, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(g_ui.calendar_panel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_ui.calendar_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void ui_render_status_modal(void)
{
    char ready[32];
    char errors[32];
    char last_sync[32];

    format_sensor_mask(g_ui.system_status.sensor_ready_mask, ready, sizeof(ready));
    format_sensor_mask(g_ui.system_status.sensor_error_mask, errors, sizeof(errors));
    format_last_sync(g_ui.system_status.last_sync_utc,
                     g_ui.system_status.utc_offset_min,
                     last_sync, sizeof(last_sync));

    (void)snprintf(g_ui.status_text, sizeof(g_ui.status_text),
                   "BLE: %s\n"
                   "Uptime: %us\n"
                   "Time: %s\n"
                   "Last set: %s\n"
                   "RTC: %s\n"
                   "Ready: %s\n"
                   "Errors: %s\n"
                   "Storage: %s\n"
                   "Theme: %s",
                   g_ui.system_status.ble_connected ? "Connected" : "Waiting",
                   g_ui.system_status.uptime_s,
                   time_source_name(g_ui.system_status.time_source),
                   last_sync,
                   rtc_health_name(g_ui.system_status.rtc_health),
                   ready,
                   errors,
                   storage_state_name(g_ui.system_status.storage.migration_state),
                   ui_theme_name_by_index(g_ui.system_status.theme_index));

    if (g_ui.status_title != NULL) {
        lv_label_set_text(g_ui.status_title, "SYSTEM STATUS");
    }
    if (g_ui.status_label != NULL) {
        lv_label_set_text(g_ui.status_label, g_ui.status_text);
    }
}

static void ui_show_modal_kind(enum ui_modal_kind kind)
{
    ui_close_calendar_panel();
    ui_hide_active_modal();

    if (kind == UI_MODAL_STATUS) {
        if (g_ui.status_backdrop != NULL) {
            lv_obj_clear_flag(g_ui.status_backdrop, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_ui.status_backdrop);
        }
        if (g_ui.status_modal != NULL) {
            lv_obj_clear_flag(g_ui.status_modal, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_ui.status_modal);
        }
        g_ui.active_modal = UI_MODAL_STATUS;
        ui_render_status_modal();
    }
}

void ui_hide_active_modal(void)
{
    switch (g_ui.active_modal) {
    case UI_MODAL_STATUS:
        if (g_ui.status_modal != NULL) {
            lv_obj_add_flag(g_ui.status_modal, LV_OBJ_FLAG_HIDDEN);
        }
        if (g_ui.status_backdrop != NULL) {
            lv_obj_add_flag(g_ui.status_backdrop, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    case UI_MODAL_TIME_EDITOR:
        ui_hide_time_editor_modal();
        break;
    case UI_MODAL_NONE:
    default:
        break;
    }

    g_ui.active_modal = UI_MODAL_NONE;
}

static const char *time_source_name(enum time_source source)
{
    switch (source) {
    case TIME_SOURCE_RTC:
        return "RTC";
    case TIME_SOURCE_BLE:
        return "BLE";
    case TIME_SOURCE_CHECKPOINT:
        return "Checkpoint";
    case TIME_SOURCE_MANUAL:
        return "Manual";
    case TIME_SOURCE_NONE:
    default:
        return "Waiting";
    }
}

static const char *rtc_health_name(enum rtc_health health)
{
    switch (health) {
    case RTC_HEALTH_OK:
        return "OK";
    case RTC_HEALTH_INVALID:
        return "Invalid";
    case RTC_HEALTH_IO_ERROR:
    default:
        return "I/O error";
    }
}

static const char *storage_state_name(enum storage_migration_state state)
{
    switch (state) {
    case STORAGE_MIGRATION_MIGRATED_LEGACY:
        return "Legacy migrated";
    case STORAGE_MIGRATION_DEFAULTS_USED:
        return "Defaults used";
    case STORAGE_MIGRATION_BACKEND_ERROR:
        return "Backend error";
    case STORAGE_MIGRATION_OK:
    default:
        return "OK";
    }
}

static const char *storage_state_compact_name(enum storage_migration_state state)
{
    switch (state) {
    case STORAGE_MIGRATION_MIGRATED_LEGACY:
        return "Legacy";
    case STORAGE_MIGRATION_DEFAULTS_USED:
        return "Defaults";
    case STORAGE_MIGRATION_BACKEND_ERROR:
        return "Backend";
    case STORAGE_MIGRATION_OK:
    default:
        return "OK";
    }
}

static const char *power_state_name(enum power_state state)
{
    switch (state) {
    case POWER_STATE_IDLE:
        return "Idle";
    case POWER_STATE_SLEEP:
        return "Sleep";
    case POWER_STATE_ACTIVE:
    default:
        return "Active";
    }
}

static void append_sensor_name(char *buf, size_t size, bool *first, const char *name)
{
    size_t used = strlen(buf);

    if (used >= (size - 1U)) {
        return;
    }

    if (!*first) {
        (void)snprintf(buf + used, size - used, ",");
        used = strlen(buf);
    }

    (void)snprintf(buf + used, size - used, "%s", name);
    *first = false;
}

static void format_sensor_mask(uint8_t mask, char *buf, size_t size)
{
    bool first = true;

    if (buf == NULL || size == 0U) {
        return;
    }

    buf[0] = '\0';

    if (mask & SNAP_VALID_ENV) {
        append_sensor_name(buf, size, &first, "Env");
    }
    if (mask & SNAP_VALID_PRESS) {
        append_sensor_name(buf, size, &first, "Press");
    }
    if (mask & SNAP_VALID_MOTION) {
        append_sensor_name(buf, size, &first, "Motion");
    }
    if (mask & SNAP_VALID_MAG) {
        append_sensor_name(buf, size, &first, "Mag");
    }
    if (first) {
        (void)snprintf(buf, size, "None");
    }
}

static void format_sensor_mask_inline(uint8_t mask, char *buf, size_t size)
{
    bool first = true;
    size_t used = 0U;

    if (buf == NULL || size == 0U) {
        return;
    }

    buf[0] = '\0';

    if (mask & SNAP_VALID_ENV) {
        (void)snprintf(buf + used, size - used, "%sEnv", first ? "" : " ");
        first = false;
        used = strlen(buf);
    }
    if (mask & SNAP_VALID_PRESS) {
        (void)snprintf(buf + used, size - used, "%sPress", first ? "" : " ");
        first = false;
        used = strlen(buf);
    }
    if (mask & SNAP_VALID_MOTION) {
        (void)snprintf(buf + used, size - used, "%sMotion", first ? "" : " ");
        first = false;
        used = strlen(buf);
    }
    if (mask & SNAP_VALID_MAG) {
        (void)snprintf(buf + used, size - used, "%sMag", first ? "" : " ");
        first = false;
        used = strlen(buf);
    }
    if (first) {
        (void)snprintf(buf, size, "None");
    }
}

static void format_last_sync(uint32_t last_sync_utc, int16_t utc_offset_min,
                             char *buf, size_t size)
{
    struct civil_datetime local_dt;

    if (buf == NULL || size == 0U) {
        return;
    }

    if (last_sync_utc == 0U) {
        (void)snprintf(buf, size, "Never");
        return;
    }

    if (time_utils_unix_to_local_datetime(last_sync_utc, utc_offset_min, &local_dt)) {
        (void)snprintf(buf, size, "%04d-%02d-%02d %02d:%02d",
                       local_dt.year, local_dt.month, local_dt.day,
                       local_dt.hour, local_dt.minute);
        return;
    }

    (void)snprintf(buf, size, "%u", last_sync_utc);
}

static void format_last_sync_compact(uint32_t last_sync_utc, int16_t utc_offset_min,
                                     char *buf, size_t size)
{
    struct civil_datetime local_dt;

    if (buf == NULL || size == 0U) {
        return;
    }

    if (last_sync_utc == 0U) {
        (void)snprintf(buf, size, "Never");
        return;
    }

    if (time_utils_unix_to_local_datetime(last_sync_utc, utc_offset_min, &local_dt)) {
        (void)snprintf(buf, size, "%02d-%02d %02d:%02d",
                       local_dt.month, local_dt.day,
                       local_dt.hour, local_dt.minute);
        return;
    }

    (void)snprintf(buf, size, "%u", last_sync_utc);
}

static void ui_render_diagnostic_screen(void)
{
    char ready[32];
    char errors[32];
    char last_sync_compact[24];
    char line1[80];
    char line2[80];
    char masks[40];

    format_sensor_mask_inline(g_ui.system_status.sensor_ready_mask, ready, sizeof(ready));
    format_sensor_mask_inline(g_ui.system_status.sensor_error_mask, errors, sizeof(errors));
    format_last_sync_compact(g_ui.system_status.last_sync_utc,
                             g_ui.system_status.utc_offset_min,
                             last_sync_compact, sizeof(last_sync_compact));

    (void)snprintf(g_ui.diagnostic_conn_time_text,
                   sizeof(g_ui.diagnostic_conn_time_text),
                   "BLE %s | Time %s | RTC %s\n"
                   "Time %s | Last %s%s",
                   g_ui.system_status.ble_connected ? "Connected" : "Waiting",
                   g_ui.system_status.time_synced ? "Yes" : "No",
                   rtc_health_name(g_ui.system_status.rtc_health),
                   time_source_name(g_ui.system_status.time_source),
                   last_sync_compact,
                   (g_ui.system_status.last_rtc_error != 0)
                       ? " | Err"
                       : "");

    (void)snprintf(line1, sizeof(line1), "Storage %s | Schema %u",
                   storage_state_compact_name(g_ui.system_status.storage.migration_state),
                   g_ui.system_status.storage.schema_version);
    (void)snprintf(line2, sizeof(line2), "Power %s | BL %s",
                   power_state_name(g_ui.system_status.power_state),
                   g_ui.system_status.backlight_available ? "Yes" : "No");
    if (g_ui.system_status.storage.defaults_mask != 0U ||
        g_ui.system_status.storage.corrupt_mask != 0U) {
        (void)snprintf(masks, sizeof(masks), " | D:%02lX C:%02lX",
                       (unsigned long)g_ui.system_status.storage.defaults_mask,
                       (unsigned long)g_ui.system_status.storage.corrupt_mask);
    } else {
        masks[0] = '\0';
    }
    (void)snprintf(g_ui.diagnostic_storage_power_text,
                   sizeof(g_ui.diagnostic_storage_power_text),
                   "%s\n%s%s",
                   line1, line2, masks);

    (void)snprintf(line1, sizeof(line1), "Ready %s", ready);
    if ((g_ui.system_status.sensor_ready_mask & SNAP_VALID_ENV) != 0U &&
        (g_ui.system_status.sensor_ready_mask & SNAP_VALID_PRESS) != 0U) {
        (void)snprintf(line2, sizeof(line2),
                       "Err %s | %.1fC %.0f%% | P %.1f",
                       errors,
                       (double)g_ui.system_status.latest_sensors.temperature,
                       (double)g_ui.system_status.latest_sensors.humidity,
                       (double)(g_ui.system_status.latest_sensors.pressure * 10.0f));
    } else if ((g_ui.system_status.sensor_ready_mask & SNAP_VALID_ENV) != 0U) {
        (void)snprintf(line2, sizeof(line2),
                       "Err %s | %.1fC %.0f%% | P N/A",
                       errors,
                       (double)g_ui.system_status.latest_sensors.temperature,
                       (double)g_ui.system_status.latest_sensors.humidity);
    } else if ((g_ui.system_status.sensor_ready_mask & SNAP_VALID_PRESS) != 0U) {
        (void)snprintf(line2, sizeof(line2),
                       "Err %s | Env N/A | P %.1f",
                       errors,
                       (double)(g_ui.system_status.latest_sensors.pressure * 10.0f));
    } else {
        (void)snprintf(line2, sizeof(line2), "Err %s | Env N/A | P N/A", errors);
    }

    (void)snprintf(g_ui.diagnostic_sensors_text,
                   sizeof(g_ui.diagnostic_sensors_text),
                   "%s\n%s",
                   line1, line2);

    (void)snprintf(g_ui.diagnostic_activity_text,
                   sizeof(g_ui.diagnostic_activity_text),
                   "Steps %u | Day %u\n"
                   "Up %us | Theme %s",
                   g_ui.system_status.step_count,
                   g_ui.system_status.last_local_day,
                   g_ui.system_status.uptime_s,
                   ui_theme_name_by_index(g_ui.system_status.theme_index));

    if (g_ui.diagnostic_label_conn_time != NULL) {
        lv_label_set_text(g_ui.diagnostic_label_conn_time, g_ui.diagnostic_conn_time_text);
    }
    if (g_ui.diagnostic_label_storage_power != NULL) {
        lv_label_set_text(g_ui.diagnostic_label_storage_power,
                          g_ui.diagnostic_storage_power_text);
    }
    if (g_ui.diagnostic_label_sensors != NULL) {
        lv_label_set_text(g_ui.diagnostic_label_sensors, g_ui.diagnostic_sensors_text);
    }
    if (g_ui.diagnostic_label_activity != NULL) {
        lv_label_set_text(g_ui.diagnostic_label_activity, g_ui.diagnostic_activity_text);
    }
}

void ui_refresh_status_text(void)
{
    if (g_ui.active_modal != UI_MODAL_STATUS) {
        return;
    }

    ui_render_status_modal();

    if (g_ui.status_label != NULL) {
        lv_label_set_text(g_ui.status_label, g_ui.status_text);
    }
}

void ui_refresh_diagnostic_screen(void)
{
    ui_render_diagnostic_screen();
}

void ui_toggle_status_popup(void)
{
    if (g_ui.status_modal == NULL || g_ui.status_backdrop == NULL) {
        return;
    }

    if (g_ui.active_modal == UI_MODAL_STATUS) {
        ui_hide_active_modal();
    } else {
        ui_show_modal_kind(UI_MODAL_STATUS);
    }
}

void ui_set_ble_status(bool connected)
{
    g_ui.ble_connected = connected;
    g_ui.system_status.ble_connected = connected;

    if (g_ui.active_modal == UI_MODAL_STATUS &&
        g_ui.status_modal != NULL &&
        !lv_obj_has_flag(g_ui.status_modal, LV_OBJ_FLAG_HIDDEN)) {
        ui_refresh_status_text();
    }
}

void ui_update_uptime(uint32_t uptime_sec)
{
    g_ui.uptime_seconds = uptime_sec;
    g_ui.system_status.uptime_s = uptime_sec;

    if (g_ui.active_modal == UI_MODAL_STATUS &&
        g_ui.status_modal != NULL &&
        !lv_obj_has_flag(g_ui.status_modal, LV_OBJ_FLAG_HIDDEN)) {
        ui_refresh_status_text();
    }
}

void ui_update_system_status(const struct system_status_snapshot *status)
{
    if (status == NULL) {
        return;
    }

    g_ui.system_status = *status;
    g_ui.ble_connected = status->ble_connected;
    g_ui.uptime_seconds = status->uptime_s;
    ui_refresh_diagnostic_screen();

    if (g_ui.active_modal == UI_MODAL_STATUS &&
        g_ui.status_modal != NULL &&
        !lv_obj_has_flag(g_ui.status_modal, LV_OBJ_FLAG_HIDDEN)) {
        ui_refresh_status_text();
    }
}
