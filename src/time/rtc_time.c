/* RTC Time Management — SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/logging/log.h>
#include <time.h>

#include "control/checkpoint_policy.h"
#include "time/rtc_time.h"
#include "storage/storage.h"
#include "time/time_restore_policy.h"
#include "time/time_utils.h"

LOG_MODULE_REGISTER(rtc_time, CONFIG_LOG_DEFAULT_LEVEL);

#define RTC_READ_ATTEMPTS       5
#define RTC_READ_RETRY_DELAY_MS 50
#define RTC_BUS_LABEL           "Arduino I2C D14/D15"
#define RTC_WIRING_HINT         "D14/D15/IOREF wiring"

static const struct device *rtc_dev;

struct time_tick_state {
    time_second_tick_handler_t handler;
    void *handler_user_data;
    bool hardware_backed;
    bool enabled;
};

struct time_state {
    int64_t offset_sec;
    bool synced;
    bool rtc_present;
    enum time_source source;
    enum rtc_health rtc_health;
    uint32_t last_sync_utc;
    int16_t utc_offset_min;
    uint32_t last_local_day;
    int last_rtc_error;
};

static struct time_tick_state g_time_tick = {
    .handler = NULL,
    .handler_user_data = NULL,
    .hardware_backed = false,
    .enabled = false,
};

static struct time_state g_time_state = {
    .offset_sec = 0,
    .synced = false,
    .rtc_present = false,
    .source = TIME_SOURCE_NONE,
    .rtc_health = RTC_HEALTH_IO_ERROR,
    .last_sync_utc = 0,
    .utc_offset_min = 0,
    .last_local_day = 0,
    .last_rtc_error = -ENODEV,
};

K_MUTEX_DEFINE(mtx_time);

static int rtc_read_time_with_retry(struct rtc_time *rt)
{
    int err = -ENODEV;

    if (rt == NULL) {
        return -EINVAL;
    }

    for (int attempt = 0; attempt < RTC_READ_ATTEMPTS; attempt++) {
        err = rtc_get_time(rtc_dev, rt);
        if (err == 0 || err == -ENODATA) {
            break;
        }
        if (attempt < (RTC_READ_ATTEMPTS - 1)) {
            k_msleep(RTC_READ_RETRY_DELAY_MS);
        }
    }

    return err;
}

static time_t rtc_time_to_unix(const struct rtc_time *rt)
{
    struct tm t = {0};
    t.tm_sec  = rt->tm_sec;
    t.tm_min  = rt->tm_min;
    t.tm_hour = rt->tm_hour;
    t.tm_mday = rt->tm_mday;
    t.tm_mon  = rt->tm_mon;
    t.tm_year = rt->tm_year;
    t.tm_isdst = -1;
    return mktime(&t);
}

static void unix_to_rtc_time(time_t timestamp, struct rtc_time *rt)
{
    struct tm t;

    gmtime_r(&timestamp, &t);
    rt->tm_sec   = t.tm_sec;
    rt->tm_min   = t.tm_min;
    rt->tm_hour  = t.tm_hour;
    rt->tm_mday  = t.tm_mday;
    rt->tm_mon   = t.tm_mon;
    rt->tm_year  = t.tm_year;
    rt->tm_wday  = t.tm_wday;
    rt->tm_yday  = t.tm_yday;
    rt->tm_isdst = t.tm_isdst;
    rt->tm_nsec  = 0;
}

static bool time_read_cached_unix(uint32_t *timestamp_out)
{
    bool synced;
    int64_t offset_sec;
    int64_t now_s;

    if (timestamp_out == NULL) {
        return false;
    }

    k_mutex_lock(&mtx_time, K_FOREVER);
    synced = g_time_state.synced;
    offset_sec = g_time_state.offset_sec;
    k_mutex_unlock(&mtx_time);

    if (!synced) {
        return false;
    }

    now_s = k_uptime_get() / 1000;
    *timestamp_out = (uint32_t)(offset_sec + now_s);
    return true;
}

static void time_update_state_from_rtc_timestamp(uint32_t timestamp)
{
    int64_t up_s = k_uptime_get() / 1000;

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.offset_sec = (int64_t)timestamp - up_s;
    g_time_state.synced = true;
    g_time_state.rtc_present = true;
    if (g_time_state.source != TIME_SOURCE_BLE &&
        g_time_state.source != TIME_SOURCE_MANUAL) {
        g_time_state.source = TIME_SOURCE_RTC;
    }
    g_time_state.rtc_health = RTC_HEALTH_OK;
    g_time_state.last_rtc_error = 0;
    k_mutex_unlock(&mtx_time);
}

static void time_restore_cached_timestamp(uint32_t timestamp,
                                          enum time_source source,
                                          bool rtc_present,
                                          enum rtc_health health,
                                          int rtc_error)
{
    int64_t up_s = k_uptime_get() / 1000;

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.offset_sec = (int64_t)timestamp - up_s;
    g_time_state.synced = true;
    g_time_state.source = source;
    g_time_state.rtc_present = rtc_present;
    g_time_state.rtc_health = health;
    g_time_state.last_rtc_error = rtc_error;
    k_mutex_unlock(&mtx_time);
}

static bool time_restore_checkpoint(uint32_t checkpoint_utc,
                                    bool rtc_present,
                                    enum rtc_health health,
                                    int rtc_error,
                                    const char *reason)
{
    struct time_restore_policy_decision decision =
        time_restore_policy_select(false, 0U, checkpoint_utc);

    if (decision.source != TIME_SOURCE_CHECKPOINT ||
        !decision.has_timestamp) {
        return false;
    }

    time_restore_cached_timestamp(decision.timestamp,
                                  decision.source,
                                  rtc_present,
                                  health,
                                  rtc_error);
    LOG_WRN("%s; restored last known time checkpoint: %u (stale until next BLE sync)",
            reason, checkpoint_utc);
    return true;
}

static void time_note_rtc_failure(int err)
{
    enum rtc_health health = (err == -ENODATA) ? RTC_HEALTH_INVALID : RTC_HEALTH_IO_ERROR;

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.rtc_present = rtc_dev && device_is_ready(rtc_dev);
    g_time_state.rtc_health = health;
    g_time_state.last_rtc_error = err;
    k_mutex_unlock(&mtx_time);
}

static bool time_read_rtc_unix(uint32_t *timestamp_out)
{
    struct rtc_time rt;
    time_t stored;
    int err;

    if (timestamp_out == NULL || !rtc_dev || !device_is_ready(rtc_dev)) {
        return false;
    }

    err = rtc_read_time_with_retry(&rt);
    if (err == 0) {
        stored = rtc_time_to_unix(&rt);
        if (stored >= MIN_VALID_TIMESTAMP && stored <= MAX_VALID_TIMESTAMP) {
            *timestamp_out = (uint32_t)stored;
            time_update_state_from_rtc_timestamp(*timestamp_out);
            return true;
        }

        err = -ENODATA;
    }

    time_note_rtc_failure(err);
    return false;
}

#if defined(CONFIG_RTC_UPDATE)
static void rtc_time_update_handler(const struct device *dev, void *user_data)
{
    time_second_tick_handler_t handler;
    void *handler_user_data;

    ARG_UNUSED(dev);
    ARG_UNUSED(user_data);

    k_mutex_lock(&mtx_time, K_FOREVER);
    handler = g_time_tick.handler;
    handler_user_data = g_time_tick.handler_user_data;
    k_mutex_unlock(&mtx_time);

    if (handler != NULL) {
        handler(handler_user_data);
    }
}
#endif

static void time_detect_hardware_tick_support(void)
{
#if defined(CONFIG_RTC_UPDATE)
    int err;

    if (!rtc_dev || !device_is_ready(rtc_dev)) {
        return;
    }

    err = rtc_update_set_callback(rtc_dev, NULL, NULL);
    if (err == 0) {
        k_mutex_lock(&mtx_time, K_FOREVER);
        g_time_tick.hardware_backed = true;
        g_time_tick.enabled = false;
        k_mutex_unlock(&mtx_time);
        LOG_INF("RTC second tick available via hardware callback");
    } else if (err != -ENOSYS && err != -ENOTSUP) {
        LOG_WRN("RTC second tick probe failed: %d", err);
    }
#endif
}

static int16_t time_effective_utc_offset(void)
{
    int16_t offset;

    k_mutex_lock(&mtx_time, K_FOREVER);
    offset = g_time_state.utc_offset_min;
    k_mutex_unlock(&mtx_time);

    return time_restore_policy_normalize_utc_offset(offset);
}

static void time_apply_timestamp(uint32_t unix_utc_s,
                                 int16_t utc_offset_min,
                                 enum time_source source)
{
    int64_t up_s = k_uptime_get() / 1000;
    int64_t offset_sec = (int64_t)unix_utc_s - up_s;
    uint32_t local_day = time_utils_local_day_key(unix_utc_s, utc_offset_min);

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.offset_sec = offset_sec;
    g_time_state.synced = true;
    g_time_state.source = source;
    g_time_state.last_sync_utc = unix_utc_s;
    g_time_state.utc_offset_min = utc_offset_min;
    g_time_state.last_local_day = local_day;
    k_mutex_unlock(&mtx_time);

    storage_save_last_sync(unix_utc_s);
    storage_save_last_known_unix(unix_utc_s);
    storage_save_utc_offset_min(utc_offset_min);
    storage_save_last_local_day(local_day);
}

static void time_write_rtc_timestamp(uint32_t unix_utc_s)
{
    struct rtc_time rt;
    struct rtc_time verify;
    int err;

    if (!rtc_dev || !device_is_ready(rtc_dev)) {
        return;
    }

    unix_to_rtc_time((time_t)unix_utc_s, &rt);
    err = rtc_set_time(rtc_dev, &rt);
    if (err == 0) {
        err = rtc_get_time(rtc_dev, &verify);
        k_mutex_lock(&mtx_time, K_FOREVER);
        g_time_state.rtc_present = true;
        if (err == 0) {
            g_time_state.rtc_health = RTC_HEALTH_OK;
            g_time_state.last_rtc_error = 0;
        } else {
            g_time_state.rtc_health = RTC_HEALTH_IO_ERROR;
            g_time_state.last_rtc_error = err;
        }
        k_mutex_unlock(&mtx_time);
        if (err == 0) {
            LOG_INF("RTC hardware updated");
        } else {
            LOG_ERR("RTC readback failed: %d", err);
        }
    } else {
        k_mutex_lock(&mtx_time, K_FOREVER);
        g_time_state.rtc_present = true;
        g_time_state.rtc_health = RTC_HEALTH_IO_ERROR;
        g_time_state.last_rtc_error = err;
        k_mutex_unlock(&mtx_time);
        LOG_ERR("RTC write failed: %d", err);
    }
}

static void update_time_state_from_payload(const struct time_sync_payload *payload)
{
    time_apply_timestamp(payload->unix_utc_s,
                         payload->utc_offset_min,
                         TIME_SOURCE_BLE);
    time_write_rtc_timestamp(payload->unix_utc_s);

    LOG_INF("Time synced via BLE: %u (offset=%d)", payload->unix_utc_s,
            payload->utc_offset_min);
}

static bool validate_payload(const struct time_sync_payload *payload)
{
    if (payload == NULL) {
        return false;
    }

    if (payload->unix_utc_s < MIN_VALID_TIMESTAMP ||
        payload->unix_utc_s > MAX_VALID_TIMESTAMP) {
        return false;
    }

    if (payload->utc_offset_min < TIME_SYNC_UTC_OFFSET_MIN ||
        payload->utc_offset_min > TIME_SYNC_UTC_OFFSET_MAX) {
        return false;
    }

    return true;
}

void rtc_time_init(void)
{
    int err;
    bool had_persisted_sync;
    uint32_t last_known_unix_utc;
    struct rtc_time rt;

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.last_sync_utc = storage_load_last_sync();
    g_time_state.utc_offset_min = storage_load_utc_offset_min();
    g_time_state.last_local_day = storage_load_last_local_day();
    last_known_unix_utc = storage_load_last_known_unix();
    had_persisted_sync = g_time_state.last_sync_utc != 0U;
    g_time_state.synced = false;
    g_time_state.source = TIME_SOURCE_NONE;
    g_time_state.rtc_present = false;
    g_time_state.rtc_health = RTC_HEALTH_IO_ERROR;
    g_time_state.last_rtc_error = -ENODEV;
    k_mutex_unlock(&mtx_time);

#if DT_NODE_HAS_STATUS(DT_NODELABEL(rv8263), okay)
    rtc_dev = DEVICE_DT_GET(DT_NODELABEL(rv8263));
#else
    rtc_dev = NULL;
    LOG_WRN("RTC node not found in device tree");
    if (!time_restore_checkpoint(last_known_unix_utc,
                                 false,
                                 RTC_HEALTH_IO_ERROR,
                                 -ENODEV,
                                 "RTC node not found")) {
        LOG_INF("Waiting for first BLE sync");
    }
    return;
#endif

    if (!rtc_dev || !device_is_ready(rtc_dev)) {
        LOG_ERR("RTC device not ready — check %s", RTC_WIRING_HINT);
        (void)time_restore_checkpoint(last_known_unix_utc,
                                      false,
                                      RTC_HEALTH_IO_ERROR,
                                      -ENODEV,
                                      "RTC device not ready");
        return;
    }

    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_state.rtc_present = true;
    k_mutex_unlock(&mtx_time);

    LOG_INF("RTC ready (RV-8263-C8 on %s)", RTC_BUS_LABEL);
    time_detect_hardware_tick_support();

    err = rtc_read_time_with_retry(&rt);

    if (err == 0) {
        time_t stored = rtc_time_to_unix(&rt);
        if (stored >= MIN_VALID_TIMESTAMP && stored <= MAX_VALID_TIMESTAMP) {
            struct time_restore_policy_decision decision =
                time_restore_policy_select(true,
                                           (uint32_t)stored,
                                           last_known_unix_utc);

            if (decision.has_timestamp) {
                time_restore_cached_timestamp(decision.timestamp,
                                              decision.source,
                                              true,
                                              RTC_HEALTH_OK,
                                              0);
                LOG_INF("RTC time restored: %u", decision.timestamp);
            }
        } else {
            const bool restored_checkpoint =
                time_restore_checkpoint(last_known_unix_utc,
                                        true,
                                        RTC_HEALTH_INVALID,
                                        -ENODATA,
                                        "RTC time invalid");

            if (!restored_checkpoint) {
                k_mutex_lock(&mtx_time, K_FOREVER);
                g_time_state.synced = false;
                g_time_state.source = TIME_SOURCE_NONE;
                g_time_state.rtc_health = RTC_HEALTH_INVALID;
                g_time_state.last_rtc_error = -ENODATA;
                k_mutex_unlock(&mtx_time);
            }
            if (!restored_checkpoint && had_persisted_sync) {
                LOG_WRN("RTC time invalid (%u), waiting for BLE sync",
                        (uint32_t)stored);
            } else if (!restored_checkpoint) {
                LOG_INF("RTC not initialized yet, waiting for first BLE sync");
            }
        }
    } else if (err == -ENODATA) {
        const bool restored_checkpoint =
            time_restore_checkpoint(last_known_unix_utc,
                                    true,
                                    RTC_HEALTH_INVALID,
                                    err,
                                    "RTC contains invalid data");

        if (!restored_checkpoint) {
            k_mutex_lock(&mtx_time, K_FOREVER);
            g_time_state.synced = false;
            g_time_state.source = TIME_SOURCE_NONE;
            g_time_state.rtc_health = RTC_HEALTH_INVALID;
            g_time_state.last_rtc_error = err;
            k_mutex_unlock(&mtx_time);
        }
        if (!restored_checkpoint && had_persisted_sync) {
            LOG_WRN("RTC contains invalid data, waiting for BLE sync");
        } else if (!restored_checkpoint) {
            LOG_INF("RTC not initialized yet, waiting for first BLE sync");
        }
    } else {
        if (!time_restore_checkpoint(last_known_unix_utc,
                                     true,
                                     RTC_HEALTH_IO_ERROR,
                                     err,
                                     "RTC read failed")) {
            k_mutex_lock(&mtx_time, K_FOREVER);
            g_time_state.synced = false;
            g_time_state.source = TIME_SOURCE_NONE;
            g_time_state.rtc_health = RTC_HEALTH_IO_ERROR;
            g_time_state.last_rtc_error = err;
            k_mutex_unlock(&mtx_time);
            LOG_ERR("RTC read failed: %d", err);
        }
    }
}

bool time_sync_from_ble_payload(const struct time_sync_payload *payload)
{
    if (!validate_payload(payload)) {
        LOG_WRN("Rejected invalid BLE payload");
        return false;
    }

    update_time_state_from_payload(payload);
    return true;
}

bool time_set_manual_local(const struct civil_datetime *local_dt)
{
    struct civil_datetime local_copy;
    int64_t unix_utc_s;
    int16_t utc_offset_min;

    if (!time_restore_policy_validate_manual_local(local_dt)) {
        LOG_WRN("Rejected manual time outside supported range");
        return false;
    }

    local_copy = *local_dt;
    local_copy.second = 0;

    utc_offset_min = time_effective_utc_offset();
    if (!time_utils_local_datetime_to_unix_utc(&local_copy,
                                               utc_offset_min,
                                               &unix_utc_s)) {
        LOG_WRN("Rejected invalid manual local time");
        return false;
    }

    if (unix_utc_s < MIN_VALID_TIMESTAMP || unix_utc_s > MAX_VALID_TIMESTAMP) {
        LOG_WRN("Rejected manual time outside valid timestamp window");
        return false;
    }

    time_apply_timestamp((uint32_t)unix_utc_s,
                         utc_offset_min,
                         TIME_SOURCE_MANUAL);
    time_write_rtc_timestamp((uint32_t)unix_utc_s);

    LOG_INF("Time set manually: %u (offset=%d)",
            (uint32_t)unix_utc_s, utc_offset_min);
    return true;
}

bool time_get_unix(uint32_t *timestamp_out)
{
    if (timestamp_out == NULL) {
        return false;
    }

    if (time_read_rtc_unix(timestamp_out)) {
        return true;
    }

    return time_read_cached_unix(timestamp_out);
}

void time_get_status(struct time_status_snapshot *out)
{
    if (out == NULL) {
        return;
    }

    k_mutex_lock(&mtx_time, K_FOREVER);
    out->synced = g_time_state.synced;
    out->rtc_present = g_time_state.rtc_present;
    out->source = g_time_state.source;
    out->rtc_health = g_time_state.rtc_health;
    out->last_sync_utc = g_time_state.last_sync_utc;
    out->utc_offset_min = g_time_state.utc_offset_min;
    out->last_rtc_error = g_time_state.last_rtc_error;
    k_mutex_unlock(&mtx_time);
}

bool time_second_tick_is_hardware_backed(void)
{
    bool hardware_backed;

    k_mutex_lock(&mtx_time, K_FOREVER);
    hardware_backed = g_time_tick.hardware_backed;
    k_mutex_unlock(&mtx_time);

    return hardware_backed;
}

int time_second_tick_set_handler(time_second_tick_handler_t handler, void *user_data)
{
    k_mutex_lock(&mtx_time, K_FOREVER);
    g_time_tick.handler = handler;
    g_time_tick.handler_user_data = user_data;
    k_mutex_unlock(&mtx_time);

    return 0;
}

int time_second_tick_set_enabled(bool enabled)
{
    bool hardware_backed;
    int err;

    k_mutex_lock(&mtx_time, K_FOREVER);
    hardware_backed = g_time_tick.hardware_backed;
    k_mutex_unlock(&mtx_time);

    if (!hardware_backed) {
        return -ENOTSUP;
    }

    if (!rtc_dev || !device_is_ready(rtc_dev)) {
        return -ENODEV;
    }

    if (enabled) {
        k_mutex_lock(&mtx_time, K_FOREVER);
        if (g_time_tick.handler == NULL) {
            k_mutex_unlock(&mtx_time);
            return -EINVAL;
        }
        k_mutex_unlock(&mtx_time);
    }

#if defined(CONFIG_RTC_UPDATE)
    err = rtc_update_set_callback(rtc_dev,
                                  enabled ? rtc_time_update_handler : NULL,
                                  NULL);
    if (err == 0) {
        k_mutex_lock(&mtx_time, K_FOREVER);
        g_time_tick.enabled = enabled;
        k_mutex_unlock(&mtx_time);
    }
    return err;
#else
    ARG_UNUSED(enabled);
    return -ENOTSUP;
#endif
}
