/* Pure touch routing policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef TOUCH_ROUTE_POLICY_H
#define TOUCH_ROUTE_POLICY_H

#include <stdbool.h>

#include "input/touch_nav_grid.h"

enum touch_route_policy_route {
    TOUCH_ROUTE_POLICY_LVGL = 0,
    TOUCH_ROUTE_POLICY_WAKE,
    TOUCH_ROUTE_POLICY_PREV_SCREEN,
    TOUCH_ROUTE_POLICY_SWITCH_SCREEN,
};

enum touch_route_policy_route touch_route_policy_decide(bool sleeping,
                                                        bool navigation_allowed,
                                                        enum touch_nav_column zone);
bool touch_route_policy_forwards_to_lvgl(enum touch_route_policy_route route);

#endif
