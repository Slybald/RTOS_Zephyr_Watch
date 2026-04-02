/* Pure touch routing policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "input/touch_route_policy.h"

enum touch_route_policy_route touch_route_policy_decide(bool sleeping,
                                                        bool navigation_allowed,
                                                        enum touch_nav_column zone)
{
    if (sleeping) {
        return TOUCH_ROUTE_POLICY_WAKE;
    }

    if (!navigation_allowed) {
        return TOUCH_ROUTE_POLICY_LVGL;
    }

    switch (zone) {
    case TOUCH_NAV_COL_LEFT:
        return TOUCH_ROUTE_POLICY_PREV_SCREEN;
    case TOUCH_NAV_COL_RIGHT:
        return TOUCH_ROUTE_POLICY_SWITCH_SCREEN;
    case TOUCH_NAV_COL_CENTER:
    default:
        return TOUCH_ROUTE_POLICY_LVGL;
    }
}

bool touch_route_policy_forwards_to_lvgl(enum touch_route_policy_route route)
{
    return route == TOUCH_ROUTE_POLICY_LVGL;
}
