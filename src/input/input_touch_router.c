/* SPDX-License-Identifier: Apache-2.0 */

#define DT_DRV_COMPAT connected_watch_touch_router

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/toolchain.h>

#include "app/app_events.h"
#include "input/touch_nav_grid.h"
#include "input/touch_route_policy.h"

LOG_MODULE_REGISTER(touch_router, CONFIG_INPUT_LOG_LEVEL);

#if DT_NODE_HAS_PROP(DT_CHOSEN(zephyr_display), rotation)
#define TOUCH_ROUTER_BOOT_DISPLAY_ROTATION DT_PROP(DT_CHOSEN(zephyr_display), rotation)
#else
#define TOUCH_ROUTER_BOOT_DISPLAY_ROTATION 0
#endif

enum touch_router_route {
	TOUCH_ROUTER_ROUTE_NONE = 0,
	TOUCH_ROUTER_ROUTE_WAKE,
	TOUCH_ROUTER_ROUTE_LVGL,
	TOUCH_ROUTER_ROUTE_PREV_SCREEN,
	TOUCH_ROUTER_ROUTE_SWITCH_SCREEN,
};

struct touch_router_data {
	int32_t raw_x;
	int32_t raw_y;
	bool pressed;
	enum touch_router_route route;
};

__weak bool ui_touch_edge_navigation_allowed(void)
{
	return true;
}

static uint16_t touch_router_display_width(uint16_t raw_w, uint16_t raw_h)
{
	const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
	struct display_capabilities caps;

	if (device_is_ready(display_dev)) {
		display_get_capabilities(display_dev, &caps);
		return caps.x_resolution;
	}

	switch (TOUCH_ROUTER_BOOT_DISPLAY_ROTATION) {
	case 90:
	case 270:
		return raw_h;
	case 180:
	case 0:
	default:
		return raw_w;
	}
}

static uint16_t touch_router_current_display_rotation(void)
{
	const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
	struct display_capabilities caps;

	if (device_is_ready(display_dev)) {
		display_get_capabilities(display_dev, &caps);
		switch (caps.current_orientation) {
		case DISPLAY_ORIENTATION_ROTATED_90:
			return 90U;
		case DISPLAY_ORIENTATION_ROTATED_180:
			return 180U;
		case DISPLAY_ORIENTATION_ROTATED_270:
			return 270U;
		case DISPLAY_ORIENTATION_NORMAL:
		default:
			return 0U;
		}
	}

	return TOUCH_ROUTER_BOOT_DISPLAY_ROTATION;
}

static void touch_router_post_nav_action(enum touch_router_route route)
{
	switch (route) {
	case TOUCH_ROUTER_ROUTE_WAKE:
		(void)raw_input_post(RAW_TOUCH_WAKE);
		break;
	case TOUCH_ROUTER_ROUTE_PREV_SCREEN:
		atomic_or(&ui_action_flags, UI_ACT_PREV_SCREEN);
		break;
	case TOUCH_ROUTER_ROUTE_SWITCH_SCREEN:
		atomic_or(&ui_action_flags, UI_ACT_SWITCH_SCREEN);
		break;
	case TOUCH_ROUTER_ROUTE_LVGL:
	case TOUCH_ROUTER_ROUTE_NONE:
	default:
		break;
	}
}

static enum touch_router_route touch_router_route_from_policy(
	enum touch_route_policy_route route)
{
	switch (route) {
	case TOUCH_ROUTE_POLICY_WAKE:
		return TOUCH_ROUTER_ROUTE_WAKE;
	case TOUCH_ROUTE_POLICY_PREV_SCREEN:
		return TOUCH_ROUTER_ROUTE_PREV_SCREEN;
	case TOUCH_ROUTE_POLICY_SWITCH_SCREEN:
		return TOUCH_ROUTER_ROUTE_SWITCH_SCREEN;
	case TOUCH_ROUTE_POLICY_LVGL:
	default:
		return TOUCH_ROUTER_ROUTE_LVGL;
	}
}

static void touch_router_forward_to_proxy(const struct device *proxy_dev,
					  int32_t raw_x, int32_t raw_y,
					  bool pressed)
{
	input_report_abs(proxy_dev, INPUT_ABS_X, raw_x, false, K_FOREVER);
	input_report_abs(proxy_dev, INPUT_ABS_Y, raw_y, false, K_FOREVER);
	input_report_key(proxy_dev, INPUT_BTN_TOUCH, pressed ? 1 : 0, true, K_FOREVER);
}

static void touch_router_diag_log(const struct touch_router_data *data,
				  const char *phase,
				  int32_t disp_x, int32_t disp_y,
				  enum touch_nav_column zone)
{
#if defined(CONFIG_APP_TOUCH_DIAG) && CONFIG_APP_TOUCH_DIAG
	const char *zone_name;
	const char *route_name;

	switch (zone) {
	case TOUCH_NAV_COL_LEFT:
		zone_name = "LEFT";
		break;
	case TOUCH_NAV_COL_RIGHT:
		zone_name = "RIGHT";
		break;
	case TOUCH_NAV_COL_CENTER:
	default:
		zone_name = "CENTER";
		break;
	}

	switch (data->route) {
	case TOUCH_ROUTER_ROUTE_WAKE:
		route_name = "WAKE";
		break;
	case TOUCH_ROUTER_ROUTE_LVGL:
		route_name = "LVGL";
		break;
	case TOUCH_ROUTER_ROUTE_PREV_SCREEN:
		route_name = "PREV_SCREEN";
		break;
	case TOUCH_ROUTER_ROUTE_SWITCH_SCREEN:
		route_name = "SWITCH_SCREEN";
		break;
	case TOUCH_ROUTER_ROUTE_NONE:
	default:
		route_name = "NONE";
		break;
	}

	LOG_INF("TOUCH ROUTER %s raw=(%ld,%ld) disp=(%ld,%ld) zone=%s route=%s",
		phase, (long)data->raw_x, (long)data->raw_y,
		(long)disp_x, (long)disp_y, zone_name, route_name);
#else
	ARG_UNUSED(data);
	ARG_UNUSED(phase);
	ARG_UNUSED(disp_x);
	ARG_UNUSED(disp_y);
	ARG_UNUSED(zone);
#endif
}

static int touch_router_init(const struct device *dev)
{
	ARG_UNUSED(dev);
	return 0;
}

#define TOUCH_ROUTER_DEFINE(inst)                                                            \
	static struct touch_router_data touch_router_data_##inst;                           \
	static void touch_router_input_callback_##inst(struct input_event *evt,               \
						       void *user_data)                    \
	{                                                                                    \
		struct touch_router_data *data = user_data;                                 \
		const struct device *proxy_dev = DEVICE_DT_INST_GET(inst);                  \
		const uint16_t raw_w = DT_PROP(DT_INST_PHANDLE(inst, input), screen_width);  \
		const uint16_t raw_h = DT_PROP(DT_INST_PHANDLE(inst, input), screen_height); \
		int32_t disp_x = -1;                                                         \
		int32_t disp_y = -1;                                                         \
		enum touch_nav_column zone = TOUCH_NAV_COL_CENTER;                           \
		enum touch_router_route route = TOUCH_ROUTER_ROUTE_NONE;                     \
		bool pressed_now = data->pressed;                                            \
		const bool navigation_allowed = ui_touch_edge_navigation_allowed();          \
		const bool sleeping = atomic_get(&display_sleeping) != 0;                   \
		const uint16_t display_rotation = touch_router_current_display_rotation();   \
		bool project_ok;                                                             \
		switch (evt->code) {                                                         \
		case INPUT_ABS_X:                                                            \
			data->raw_x = evt->value;                                            \
			break;                                                               \
		case INPUT_ABS_Y:                                                            \
			data->raw_y = evt->value;                                            \
			break;                                                               \
		case INPUT_BTN_TOUCH:                                                        \
			pressed_now = evt->value != 0;                                       \
			break;                                                               \
		default:                                                                    \
			break;                                                               \
		}                                                                            \
		if (!evt->sync) {                                                            \
			return;                                                             \
		}                                                                            \
		project_ok = touch_nav_project_raw_to_display(data->raw_x, data->raw_y,     \
							      raw_w, raw_h,                   \
							      display_rotation,              \
							      &disp_x, &disp_y);            \
		if (project_ok) {                                                            \
			zone = touch_nav_classify_display_x(disp_x,                            \
							    touch_router_display_width(raw_w, raw_h)); \
		}                                                                            \
		if (pressed_now && !data->pressed) {                                         \
			route = touch_router_route_from_policy(                         \
				touch_route_policy_decide(sleeping, navigation_allowed, zone)); \
			data->route = route;                                                \
			if (route == TOUCH_ROUTER_ROUTE_LVGL) {                             \
				(void)raw_input_post(RAW_TOUCH_UI_ACTIVITY);                \
				touch_router_forward_to_proxy(proxy_dev, data->raw_x,       \
							      data->raw_y, true);           \
			} else {                                                            \
				touch_router_post_nav_action(route);                        \
			}                                                                   \
			touch_router_diag_log(data, "press", disp_x, disp_y, zone);         \
			data->pressed = true;                                               \
			return;                                                             \
		}                                                                            \
		if (!pressed_now && data->pressed) {                                         \
			if (data->route == TOUCH_ROUTER_ROUTE_LVGL) {                       \
				touch_router_forward_to_proxy(proxy_dev, data->raw_x,       \
							      data->raw_y, false);          \
			}                                                                   \
			touch_router_diag_log(data, "release", disp_x, disp_y, zone);       \
			data->pressed = false;                                              \
			data->route = TOUCH_ROUTER_ROUTE_NONE;                              \
			return;                                                             \
		}                                                                            \
		if (pressed_now && data->pressed && data->route == TOUCH_ROUTER_ROUTE_LVGL) { \
			touch_router_forward_to_proxy(proxy_dev, data->raw_x,                \
						      data->raw_y, true);                 \
		}                                                                            \
	}                                                                                    \
	INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_INST_PHANDLE(inst, input)),                    \
			      touch_router_input_callback_##inst,                           \
			      &touch_router_data_##inst);                                    \
	DEVICE_DT_INST_DEFINE(inst, touch_router_init, NULL, &touch_router_data_##inst, NULL,  \
			      POST_KERNEL, CONFIG_INPUT_INIT_PRIORITY, NULL);

DT_INST_FOREACH_STATUS_OKAY(TOUCH_ROUTER_DEFINE)
