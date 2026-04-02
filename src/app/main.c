/* Connected Watch — Main Init — SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <errno.h>

#include "app/app_events.h"
#include "peripherals/backlight.h"
#include "input/buttons.h"
#include "time/rtc_time.h"
#include "sensors/sensors.h"
#include "control/controller.h"
#include "ui/ui.h"
#include "ble/ble_service.h"
#include "storage/storage.h"

LOG_MODULE_REGISTER(app, CONFIG_LOG_DEFAULT_LEVEL);

/* Kernel objects — owned by main, extern'd in app_events.h */
K_MSGQ_DEFINE(event_bus, sizeof(struct event_msg), 16, 4);
K_MSGQ_DEFINE(raw_input_q, sizeof(enum raw_input), 16, 4);
K_SEM_DEFINE(sem_sensor_start, 0, 1);
K_SEM_DEFINE(sem_display_ready, 0, 1);
K_SEM_DEFINE(sem_display_wake, 0, 1);
K_MUTEX_DEFINE(mtx_sensors);

struct sensor_snapshot shared_sensors;

static void on_ble_time_update(const struct time_sync_payload *payload)
{
    int err = event_post_time_sync(payload);

    if (err == -EBUSY) {
        LOG_WRN("Event bus full, dropped BLE time sync");
    } else if (err) {
        LOG_WRN("Failed to queue BLE time sync: %d", err);
    }
}

int main(void)
{
    LOG_INF("========================================");
    LOG_INF("Connected Watch — Event-Driven Architecture");
    LOG_INF("========================================");

    k_msleep(100);

    const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    if (!device_is_ready(display_dev)) {
        LOG_ERR("Display not ready");
        return -1;
    }

    if (backlight_init() != 0) {
        LOG_WRN("Backlight GPIO control unavailable; sleep will only blank the panel");
    }

    display_blanking_off(display_dev);

    storage_init();
    rtc_time_init();
    sensors_init();

    ui_init();
    LOG_INF("UI initialized");

    if (init_buttons() != 0) {
        LOG_ERR("Button init failed");
        return -1;
    }

    controller_set_display(display_dev);

    int err = ble_init(on_ble_time_update);
    if (err) {
        LOG_ERR("BLE init failed: %d", err);
    } else {
        LOG_INF("BLE initialized");
    }

    k_sem_give(&sem_display_ready);

    LOG_INF("System operational");
    k_sleep(K_FOREVER);
    return 0;
}
