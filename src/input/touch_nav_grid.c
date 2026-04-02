/*
 * Touchscreen 3-column navigation helpers.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "input/touch_nav_grid.h"

#include <stddef.h>

static int32_t clamp_coord(int32_t value, int32_t max_value)
{
    if (max_value <= 0) {
        return 0;
    }

    if (value < 0) {
        return 0;
    }

    if (value >= max_value) {
        return max_value - 1;
    }

    return value;
}

bool touch_nav_project_raw_to_display(int32_t raw_x, int32_t raw_y,
                                      uint16_t raw_w, uint16_t raw_h,
                                      uint16_t rotation_deg,
                                      int32_t *disp_x, int32_t *disp_y)
{
    int32_t projected_x;
    int32_t projected_y;
    int32_t disp_w;
    int32_t disp_h;

    if (disp_x == NULL || disp_y == NULL || raw_x < 0 || raw_y < 0 ||
        raw_w == 0U || raw_h == 0U) {
        return false;
    }

    switch (rotation_deg) {
    case 90:
        projected_x = raw_y;
        projected_y = (int32_t)raw_w - 1 - raw_x;
        disp_w = raw_h;
        disp_h = raw_w;
        break;
    case 180:
        projected_x = (int32_t)raw_w - 1 - raw_x;
        projected_y = (int32_t)raw_h - 1 - raw_y;
        disp_w = raw_w;
        disp_h = raw_h;
        break;
    case 270:
        projected_x = (int32_t)raw_h - 1 - raw_y;
        projected_y = raw_x;
        disp_w = raw_h;
        disp_h = raw_w;
        break;
    case 0:
    default:
        projected_x = raw_x;
        projected_y = raw_y;
        disp_w = raw_w;
        disp_h = raw_h;
        break;
    }

    *disp_x = clamp_coord(projected_x, disp_w);
    *disp_y = clamp_coord(projected_y, disp_h);
    return true;
}

enum touch_nav_column touch_nav_classify_display_x(int32_t disp_x, uint16_t disp_w)
{
    int32_t clamped_x = clamp_coord(disp_x, disp_w);
    int32_t left_limit;
    int32_t right_limit;

    if (disp_w == 0U) {
        return TOUCH_NAV_COL_CENTER;
    }

    left_limit = (int32_t)disp_w / 3;
    right_limit = ((int32_t)disp_w * 2) / 3;

    if (clamped_x < left_limit) {
        return TOUCH_NAV_COL_LEFT;
    }

    if (clamped_x >= right_limit) {
        return TOUCH_NAV_COL_RIGHT;
    }

    return TOUCH_NAV_COL_CENTER;
}
