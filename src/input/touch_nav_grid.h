/*
 * Touchscreen 3-column navigation helpers.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef TOUCH_NAV_GRID_H
#define TOUCH_NAV_GRID_H

#include <stdbool.h>
#include <stdint.h>

enum touch_nav_column {
    TOUCH_NAV_COL_LEFT = 0,
    TOUCH_NAV_COL_CENTER,
    TOUCH_NAV_COL_RIGHT,
};

bool touch_nav_project_raw_to_display(int32_t raw_x, int32_t raw_y,
                                      uint16_t raw_w, uint16_t raw_h,
                                      uint16_t rotation_deg,
                                      int32_t *disp_x, int32_t *disp_y);

enum touch_nav_column touch_nav_classify_display_x(int32_t disp_x, uint16_t disp_w);

#endif /* TOUCH_NAV_GRID_H */
