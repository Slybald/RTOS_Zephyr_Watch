/*
 * Backlight control for the Adafruit TFT shield.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <errno.h>

#include "peripherals/backlight.h"

LOG_MODULE_REGISTER(backlight, CONFIG_LOG_DEFAULT_LEVEL);

#define BACKLIGHT_NODE DT_NODELABEL(display_backlight)

#if DT_NODE_HAS_STATUS(BACKLIGHT_NODE, okay)
static const struct gpio_dt_spec backlight_gpio =
    GPIO_DT_SPEC_GET(BACKLIGHT_NODE, gpios);
static bool backlight_ready;

int backlight_init(void)
{
    int ret;

    if (!gpio_is_ready_dt(&backlight_gpio)) {
        LOG_WRN("Backlight GPIO not ready");
        backlight_ready = false;
        return -ENODEV;
    }

    ret = gpio_pin_configure_dt(&backlight_gpio, GPIO_OUTPUT_INACTIVE);
    if (ret) {
        LOG_ERR("Failed to configure backlight GPIO: %d", ret);
        backlight_ready = false;
        return ret;
    }

    backlight_ready = true;
    backlight_set_enabled(true);
    LOG_INF("Backlight control ready on Arduino D3 (requires LITE/#3 jumper)");
    return 0;
}

void backlight_set_enabled(bool enabled)
{
    if (!backlight_ready) {
        return;
    }

    (void)gpio_pin_set_dt(&backlight_gpio, enabled ? 1 : 0);
}

bool backlight_is_available(void)
{
    return backlight_ready;
}

#else

int backlight_init(void)
{
    return -ENODEV;
}

void backlight_set_enabled(bool enabled)
{
    ARG_UNUSED(enabled);
}

bool backlight_is_available(void)
{
    return false;
}

#endif
