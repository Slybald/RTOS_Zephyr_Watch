#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "input/touch_route_policy.h"
#include "input/touch_nav_grid.h"
#include "test_suite.h"

static void test_touch_nav_projection_rotation_90(void)
{
    int32_t disp_x;
    int32_t disp_y;

    assert(touch_nav_project_raw_to_display(20, 309, 240U, 320U, 90U,
                                            &disp_x, &disp_y));
    assert(disp_x == 309);
    assert(disp_y == 219);

    assert(touch_nav_project_raw_to_display(97, 180, 240U, 320U, 90U,
                                            &disp_x, &disp_y));
    assert(disp_x == 180);
    assert(disp_y == 142);
}

static void test_touch_nav_projection_other_rotations(void)
{
    int32_t disp_x;
    int32_t disp_y;

    assert(touch_nav_project_raw_to_display(10, 20, 240U, 320U, 0U,
                                            &disp_x, &disp_y));
    assert(disp_x == 10);
    assert(disp_y == 20);

    assert(touch_nav_project_raw_to_display(10, 20, 240U, 320U, 180U,
                                            &disp_x, &disp_y));
    assert(disp_x == 229);
    assert(disp_y == 299);

    assert(touch_nav_project_raw_to_display(10, 20, 240U, 320U, 270U,
                                            &disp_x, &disp_y));
    assert(disp_x == 299);
    assert(disp_y == 10);
}

static void test_touch_nav_projection_invalid_args(void)
{
    int32_t disp_x = -1;
    int32_t disp_y = -1;

    assert(!touch_nav_project_raw_to_display(-1, 10, 240U, 320U, 90U,
                                             &disp_x, &disp_y));
    assert(!touch_nav_project_raw_to_display(10, -1, 240U, 320U, 90U,
                                             &disp_x, &disp_y));
    assert(!touch_nav_project_raw_to_display(10, 10, 0U, 320U, 90U,
                                             &disp_x, &disp_y));
    assert(!touch_nav_project_raw_to_display(10, 10, 240U, 320U, 90U,
                                             NULL, &disp_y));
}

static void test_touch_nav_column_boundaries(void)
{
    assert(touch_nav_classify_display_x(0, 320U) == TOUCH_NAV_COL_LEFT);
    assert(touch_nav_classify_display_x(105, 320U) == TOUCH_NAV_COL_LEFT);
    assert(touch_nav_classify_display_x(106, 320U) == TOUCH_NAV_COL_CENTER);
    assert(touch_nav_classify_display_x(212, 320U) == TOUCH_NAV_COL_CENTER);
    assert(touch_nav_classify_display_x(213, 320U) == TOUCH_NAV_COL_RIGHT);
    assert(touch_nav_classify_display_x(319, 320U) == TOUCH_NAV_COL_RIGHT);
}

static void test_touch_route_policy(void)
{
    enum touch_route_policy_route route =
        touch_route_policy_decide(true, true, TOUCH_NAV_COL_LEFT);

    assert(route == TOUCH_ROUTE_POLICY_WAKE);
    assert(!touch_route_policy_forwards_to_lvgl(route));
    assert(touch_route_policy_decide(false, false, TOUCH_NAV_COL_LEFT) ==
           TOUCH_ROUTE_POLICY_LVGL);
    assert(touch_route_policy_decide(false, true, TOUCH_NAV_COL_LEFT) ==
           TOUCH_ROUTE_POLICY_PREV_SCREEN);
    assert(touch_route_policy_decide(false, true, TOUCH_NAV_COL_CENTER) ==
           TOUCH_ROUTE_POLICY_LVGL);
    assert(touch_route_policy_decide(false, true, TOUCH_NAV_COL_RIGHT) ==
           TOUCH_ROUTE_POLICY_SWITCH_SCREEN);
    assert(touch_route_policy_forwards_to_lvgl(TOUCH_ROUTE_POLICY_LVGL));
}

void test_input_suite(void)
{
    test_touch_nav_projection_rotation_90();
    test_touch_nav_projection_other_rotations();
    test_touch_nav_projection_invalid_args();
    test_touch_nav_column_boundaries();
    test_touch_route_policy();
}
