/*
 * UI data presentation helpers.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>

void ui_update_temp_humidity(float temp, float hum)
{
    if (g_ui.label_temp_val == NULL || g_ui.label_hum_val == NULL || g_ui.bar_hum == NULL) {
        return;
    }

    lv_label_set_text_fmt(g_ui.label_temp_val, "%.1f C", (double)temp);
    lv_label_set_text_fmt(g_ui.label_hum_val, "HUM  %.0f%%", (double)hum);
    lv_bar_set_value(g_ui.bar_hum, (int32_t)hum, LV_ANIM_ON);
}

void ui_invalidate_temp_humidity(void)
{
    if (g_ui.label_temp_val == NULL || g_ui.label_hum_val == NULL || g_ui.bar_hum == NULL) {
        return;
    }

    lv_label_set_text(g_ui.label_temp_val, "N/A");
    lv_label_set_text(g_ui.label_hum_val, "HUM  N/A");
    lv_bar_set_value(g_ui.bar_hum, 0, LV_ANIM_OFF);
}

void ui_update_pressure(float press)
{
    if (g_ui.label_press_val == NULL) {
        return;
    }

    lv_label_set_text_fmt(g_ui.label_press_val, "PRESSURE  %.1f hPa",
                          (double)(press * 10.0f));
}

void ui_invalidate_pressure(void)
{
    if (g_ui.label_press_val == NULL) {
        return;
    }

    lv_label_set_text(g_ui.label_press_val, "PRESSURE  N/A");
}

void ui_update_accel(float x, float y, float z)
{
    if (g_ui.label_accel_val == NULL) {
        return;
    }

    lv_label_set_text_fmt(g_ui.label_accel_val, "ACC  %.1f  %.1f  %.1f",
                          (double)x, (double)y, (double)z);
}

void ui_update_gyro(float x, float y, float z)
{
    if (g_ui.label_gyro_val == NULL) {
        return;
    }

    lv_label_set_text_fmt(g_ui.label_gyro_val, "GYR  %.1f  %.1f  %.1f",
                          (double)x, (double)y, (double)z);
}

void ui_invalidate_motion(void)
{
    if (g_ui.label_accel_val == NULL || g_ui.label_gyro_val == NULL) {
        return;
    }

    lv_label_set_text(g_ui.label_accel_val, "ACC  N/A");
    lv_label_set_text(g_ui.label_gyro_val, "GYR  N/A");
}

void ui_update_magnetometer(float x, float y, float z)
{
    if (g_ui.label_mag_val == NULL) {
        return;
    }

    lv_label_set_text_fmt(g_ui.label_mag_val, "MAG  %.1f  %.1f  %.1f",
                          (double)x, (double)y, (double)z);
}

void ui_invalidate_magnetometer(void)
{
    if (g_ui.label_mag_val == NULL) {
        return;
    }

    lv_label_set_text(g_ui.label_mag_val, "MAG  N/A");
}

void ui_update_datetime(int year, int month, int day,
                        int hour, int minute, int second)
{
    if (g_ui.label_datetime_small == NULL || g_ui.label_big_time == NULL ||
        g_ui.label_date == NULL || g_ui.arc_seconds == NULL) {
        return;
    }

    snprintf(g_ui.datetime_text, sizeof(g_ui.datetime_text),
             "%02d/%02d/%04d  %02d:%02d:%02d",
             day, month, year, hour, minute, second);
    lv_label_set_text(g_ui.label_datetime_small, g_ui.datetime_text);

    lv_label_set_text_fmt(g_ui.label_big_time, "%02d:%02d:%02d",
                          hour, minute, second);

    snprintf(g_ui.date_text, sizeof(g_ui.date_text), "%02d/%02d/%04d",
             day, month, year);
    lv_label_set_text(g_ui.label_date, g_ui.date_text);

    lv_arc_set_value(g_ui.arc_seconds, second);
}

void ui_update_calendar(int year, int month, int day)
{
    if (g_ui.calendar != NULL) {
        lv_calendar_set_today_date(g_ui.calendar, year, month, day);
        lv_calendar_set_showed_date(g_ui.calendar, year, month);
    }
}

void ui_update_compass(float heading_deg)
{
    float heading = fmodf(heading_deg, 360.0f);
    int h;
    float rad;
    float sin_a;
    float cos_a;

    if (g_ui.label_heading == NULL || g_ui.compass_needle_north == NULL ||
        g_ui.compass_needle_south == NULL) {
        return;
    }

    if (heading < 0.0f) {
        heading += 360.0f;
    }

    h = (int)(heading + 0.5f);
    if (h >= 360) {
        h = 0;
    }

    rad = heading * 0.01745329252f;
    sin_a = sinf(rad);
    cos_a = cosf(rad);

    g_ui.compass_needle_north_points[0].x = 88;
    g_ui.compass_needle_north_points[0].y = 88;
    g_ui.compass_needle_north_points[1].x = 88 + (lv_coord_t)(sin_a * 60.0f);
    g_ui.compass_needle_north_points[1].y = 88 - (lv_coord_t)(cos_a * 60.0f);

    g_ui.compass_needle_south_points[0].x = 88;
    g_ui.compass_needle_south_points[0].y = 88;
    g_ui.compass_needle_south_points[1].x = 88 - (lv_coord_t)(sin_a * 26.0f);
    g_ui.compass_needle_south_points[1].y = 88 + (lv_coord_t)(cos_a * 26.0f);

    lv_line_set_points(g_ui.compass_needle_north, g_ui.compass_needle_north_points, 2);
    lv_line_set_points(g_ui.compass_needle_south, g_ui.compass_needle_south_points, 2);

    lv_label_set_text_fmt(g_ui.label_heading, "%03d\xC2\xB0", h);
}

void ui_invalidate_compass(void)
{
    if (g_ui.label_heading == NULL || g_ui.compass_needle_north == NULL ||
        g_ui.compass_needle_south == NULL) {
        return;
    }

    g_ui.compass_needle_north_points[0].x = 88;
    g_ui.compass_needle_north_points[0].y = 88;
    g_ui.compass_needle_north_points[1].x = 88;
    g_ui.compass_needle_north_points[1].y = 28;

    g_ui.compass_needle_south_points[0].x = 88;
    g_ui.compass_needle_south_points[0].y = 88;
    g_ui.compass_needle_south_points[1].x = 88;
    g_ui.compass_needle_south_points[1].y = 114;

    lv_line_set_points(g_ui.compass_needle_north, g_ui.compass_needle_north_points, 2);
    lv_line_set_points(g_ui.compass_needle_south, g_ui.compass_needle_south_points, 2);
    lv_label_set_text(g_ui.label_heading, "---\xC2\xB0");
}

void ui_update_steps(uint32_t step_count, uint32_t goal)
{
    if (g_ui.arc_steps == NULL || g_ui.label_step_count == NULL || g_ui.label_step_goal == NULL) {
        return;
    }

    if (goal == 0U) {
        goal = 10000U;
    }

    lv_arc_set_range(g_ui.arc_steps, 0, (int32_t)goal);
    lv_arc_set_value(g_ui.arc_steps,
                     (int32_t)(step_count > goal ? goal : step_count));
    lv_label_set_text_fmt(g_ui.label_step_count, "%u", step_count);
    lv_label_set_text_fmt(g_ui.label_step_goal, "%u / %u steps", step_count, goal);
}
