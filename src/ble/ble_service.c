/*
 * BLE Service Implementation
 * Custom GATT service for sensor data notifications and time sync
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ble/ble_service.h"
#include "ble/ble_codec.h"
#include "ble/ble_policy.h"

#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/addr.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <stdio.h>
#include <string.h>

LOG_MODULE_REGISTER(ble_service, CONFIG_LOG_DEFAULT_LEVEL);

#define BLE_REQUIRED_SECURITY_LEVEL BT_SECURITY_L2

/* Custom Service UUID: 12345678-1234-5678-1234-56789abcdef0 */
#define BT_UUID_SENSOR_SERVICE_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef0)
#define BT_UUID_SENSOR_READABLE_SERVICE_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef8)

/* Characteristic UUIDs */
#define BT_UUID_WATCH_ENV_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef1)
#define BT_UUID_WATCH_PRESS_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef2)
#define BT_UUID_WATCH_MOTION_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef3)
#define BT_UUID_WATCH_TIME_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef4)
#define BT_UUID_WATCH_MAG_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef5)
#define BT_UUID_WATCH_STEPS_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef6)
#define BT_UUID_WATCH_COMPASS_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef7)
#define BT_UUID_WATCH_ENV_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef9)
#define BT_UUID_WATCH_PRESS_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdefa)
#define BT_UUID_WATCH_MOTION_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdefb)
#define BT_UUID_WATCH_MAG_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdefc)
#define BT_UUID_WATCH_STEPS_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdefd)
#define BT_UUID_WATCH_COMPASS_TEXT_VAL \
    BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdefe)

static struct bt_uuid_128 sensor_service_uuid = BT_UUID_INIT_128(BT_UUID_SENSOR_SERVICE_VAL);
static struct bt_uuid_128 sensor_readable_service_uuid =
    BT_UUID_INIT_128(BT_UUID_SENSOR_READABLE_SERVICE_VAL);
static struct bt_uuid_128 env_data_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_ENV_VAL);
static struct bt_uuid_128 pressure_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_PRESS_VAL);
static struct bt_uuid_128 motion_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_MOTION_VAL);
static struct bt_uuid_128 time_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_TIME_VAL);
static struct bt_uuid_128 mag_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_MAG_VAL);
static struct bt_uuid_128 steps_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_STEPS_VAL);
static struct bt_uuid_128 compass_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_COMPASS_VAL);
static struct bt_uuid_128 env_text_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_ENV_TEXT_VAL);
static struct bt_uuid_128 pressure_text_uuid =
    BT_UUID_INIT_128(BT_UUID_WATCH_PRESS_TEXT_VAL);
static struct bt_uuid_128 motion_text_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_MOTION_TEXT_VAL);
static struct bt_uuid_128 mag_text_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_MAG_TEXT_VAL);
static struct bt_uuid_128 steps_text_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_STEPS_TEXT_VAL);
static struct bt_uuid_128 compass_text_uuid =
    BT_UUID_INIT_128(BT_UUID_WATCH_COMPASS_TEXT_VAL);

/* Connection state */
K_MUTEX_DEFINE(mtx_ble);
static struct bt_conn *current_conn;
static bool notify_env_enabled;
static bool notify_press_enabled;
static bool notify_motion_enabled;
static bool notify_mag_enabled;
static bool notify_steps_enabled;
static bool notify_compass_enabled;
static ble_time_update_cb_t time_update_callback = NULL;
static struct time_sync_payload last_time_sync_payload;
static bool last_time_sync_payload_valid;

/* Sensor data buffers */
static uint8_t env_data[4];      /* temp(2) + hum(2) */
static uint8_t press_data[4];    /* pressure(4) */
static uint8_t motion_data[12];  /* ax,ay,az,gx,gy,gz (2 bytes each) */
static uint8_t mag_data[6];      /* mx, my, mz (2 bytes each) */
static uint8_t steps_data[4];    /* step_count (4 bytes) */
static uint8_t compass_data[2];  /* heading centideg (2 bytes) */

#define BLE_READABLE_TEXT_MAX_LEN 112

static struct {
    bool has_value;
    int16_t temp_centi;
    uint16_t hum_centi;
} env_text_state;

static struct {
    bool has_value;
    uint32_t pressure_milli_kpa;
} pressure_text_state;

static struct {
    bool has_value;
    int16_t accel_centi[3];
    int16_t gyro_centi[3];
} motion_text_state;

static struct {
    bool has_value;
    int16_t magn_milli[3];
} mag_text_state;

static struct {
    bool has_value;
    uint32_t step_count;
} steps_text_state;

static struct {
    bool has_value;
    uint16_t heading_centideg;
} compass_text_state;

static const char env_text_cud[] = "Environment (text)";
static const char pressure_text_cud[] = "Pressure (text)";
static const char motion_text_cud[] = "Motion (text)";
static const char mag_text_cud[] = "Magnetometer (text)";
static const char steps_text_cud[] = "Steps (text)";
static const char compass_text_cud[] = "Compass (text)";

static const char *ble_log_addr(const bt_addr_le_t *addr, char *buf, size_t len)
{
    if (buf == NULL || len == 0U) {
        return "<addr-buf-null>";
    }

    if (addr == NULL) {
        snprintk(buf, len, "<no-peer>");
        return buf;
    }

    bt_addr_le_to_str(addr, buf, len);
    return buf;
}

static const char *ble_log_conn_addr(const struct bt_conn *conn, char *buf, size_t len)
{
    if (conn == NULL) {
        return ble_log_addr(NULL, buf, len);
    }

    return ble_log_addr(bt_conn_get_dst(conn), buf, len);
}

static void ble_count_bonds_cb(const struct bt_bond_info *info, void *user_data)
{
    size_t *count = user_data;

    ARG_UNUSED(info);

    if (count != NULL) {
        (*count)++;
    }
}

static size_t ble_count_bonds(void)
{
    size_t count = 0U;

    bt_foreach_bond(BT_ID_DEFAULT, ble_count_bonds_cb, &count);
    return count;
}

struct ble_bond_collect_ctx {
    bt_addr_le_t peers[CONFIG_BT_MAX_PAIRED];
    size_t count;
};

static void ble_collect_bond_cb(const struct bt_bond_info *info, void *user_data)
{
    struct ble_bond_collect_ctx *ctx = user_data;

    if (info == NULL || ctx == NULL || ctx->count >= ARRAY_SIZE(ctx->peers)) {
        return;
    }

    ctx->peers[ctx->count++] = info->addr;
}

static void ble_clear_bonds_on_boot(void)
{
    struct ble_bond_collect_ctx ctx = {0};
    int err_count = 0;
    char addr[BT_ADDR_LE_STR_LEN];

    bt_foreach_bond(BT_ID_DEFAULT, ble_collect_bond_cb, &ctx);

    LOG_WRN("APP_BLE_CLEAR_BONDS_ON_BOOT enabled: clearing stored BLE bonds");

    for (size_t i = 0; i < ctx.count; i++) {
        int err = bt_unpair(BT_ID_DEFAULT, &ctx.peers[i]);

        if (err) {
            LOG_WRN("Failed to clear bond %s (err %d)",
                    ble_log_addr(&ctx.peers[i], addr, sizeof(addr)), err);
            err_count++;
            continue;
        }

        LOG_INF("Cleared bond %s",
                ble_log_addr(&ctx.peers[i], addr, sizeof(addr)));
    }

    if (err_count == 0) {
        LOG_INF("BLE bond store cleared");
    } else {
        LOG_WRN("BLE bond clear completed with %d errors", err_count);
    }
}

static struct bt_conn *ble_ref_notify_conn(const bool *notify_enabled)
{
    struct bt_conn *conn = NULL;

    if (notify_enabled == NULL) {
        return NULL;
    }

    k_mutex_lock(&mtx_ble, K_FOREVER);
    if (current_conn != NULL && *notify_enabled) {
        conn = bt_conn_ref(current_conn);
    }
    k_mutex_unlock(&mtx_ble);

    return conn;
}

static void ble_store_time_sync_payload(const struct time_sync_payload *payload)
{
    if (payload == NULL) {
        return;
    }

    k_mutex_lock(&mtx_ble, K_FOREVER);
    last_time_sync_payload = *payload;
    last_time_sync_payload_valid = true;
    k_mutex_unlock(&mtx_ble);
}

static bool ble_update_notify_flag(bool *flag, uint16_t value)
{
    bool enabled = (value == BT_GATT_CCC_NOTIFY);

    if (flag == NULL) {
        return false;
    }

    k_mutex_lock(&mtx_ble, K_FOREVER);
    *flag = enabled;
    k_mutex_unlock(&mtx_ble);

    return enabled;
}

static void ble_format_signed_fixed_1(char *buf, size_t len, int32_t raw,
                                      int32_t raw_per_tenth)
{
    bool negative = raw < 0;
    int32_t abs_raw = negative ? -raw : raw;
    int32_t tenths = (abs_raw + (raw_per_tenth / 2)) / raw_per_tenth;

    snprintf(buf, len, "%s%ld.%ld", negative ? "-" : "",
             (long)(tenths / 10), (long)(tenths % 10));
}

static void ble_format_unsigned_fixed_1(char *buf, size_t len, uint32_t raw,
                                        uint32_t raw_per_tenth)
{
    uint32_t tenths = (raw + (raw_per_tenth / 2U)) / raw_per_tenth;

    snprintf(buf, len, "%lu.%lu", (unsigned long)(tenths / 10U),
             (unsigned long)(tenths % 10U));
}

static ssize_t ble_read_text_value(struct bt_conn *conn,
                                   const struct bt_gatt_attr *attr,
                                   void *buf, uint16_t len,
                                   uint16_t offset, const char *text)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset,
                             text, strlen(text));
}

/* CCC changed callbacks */
static void env_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_env_enabled = ble_update_notify_flag(&notify_env_enabled, value);
    LOG_INF("Env notifications %s", notify_env_enabled ? "enabled" : "disabled");
}

static void press_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_press_enabled = ble_update_notify_flag(&notify_press_enabled, value);
    LOG_INF("Pressure notifications %s", notify_press_enabled ? "enabled" : "disabled");
}

static void motion_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_motion_enabled = ble_update_notify_flag(&notify_motion_enabled, value);
    LOG_INF("Motion notifications %s", notify_motion_enabled ? "enabled" : "disabled");
}

static void mag_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_mag_enabled = ble_update_notify_flag(&notify_mag_enabled, value);
    LOG_INF("Mag notifications %s", notify_mag_enabled ? "enabled" : "disabled");
}

static void steps_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_steps_enabled = ble_update_notify_flag(&notify_steps_enabled, value);
    LOG_INF("Steps notifications %s", notify_steps_enabled ? "enabled" : "disabled");
}

static void compass_ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    notify_compass_enabled = ble_update_notify_flag(&notify_compass_enabled, value);
    LOG_INF("Compass notifications %s", notify_compass_enabled ? "enabled" : "disabled");
}

/* Read callbacks */
static ssize_t read_env(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, env_data, sizeof(env_data));
}

static ssize_t read_press(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, press_data, sizeof(press_data));
}

static ssize_t read_motion(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                           void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, motion_data, sizeof(motion_data));
}

static ssize_t read_mag(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, mag_data, sizeof(mag_data));
}

static ssize_t read_steps(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, steps_data, sizeof(steps_data));
}

static ssize_t read_compass(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                            void *buf, uint16_t len, uint16_t offset)
{
    return bt_gatt_attr_read(conn, attr, buf, len, offset, compass_data, sizeof(compass_data));
}

static ssize_t read_env_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    char temp_text[16];
    char hum_text[16];
    int16_t temp_centi;
    uint16_t hum_centi;
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = env_text_state.has_value;
    temp_centi = env_text_state.temp_centi;
    hum_centi = env_text_state.hum_centi;
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        ble_format_signed_fixed_1(temp_text, sizeof(temp_text), temp_centi, 10);
        ble_format_unsigned_fixed_1(hum_text, sizeof(hum_text), hum_centi, 10U);
        snprintf(text, sizeof(text), "TEMP %s C | HUM %s %%", temp_text, hum_text);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

static ssize_t read_press_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    char pressure_text[16];
    uint32_t pressure_milli_kpa;
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = pressure_text_state.has_value;
    pressure_milli_kpa = pressure_text_state.pressure_milli_kpa;
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        ble_format_unsigned_fixed_1(pressure_text, sizeof(pressure_text),
                                    pressure_milli_kpa, 10U);
        snprintf(text, sizeof(text), "PRESSURE %s hPa", pressure_text);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

static ssize_t read_motion_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    char accel_text[3][16];
    char gyro_text[3][16];
    int16_t accel_centi[3];
    int16_t gyro_centi[3];
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = motion_text_state.has_value;
    memcpy(accel_centi, motion_text_state.accel_centi, sizeof(accel_centi));
    memcpy(gyro_centi, motion_text_state.gyro_centi, sizeof(gyro_centi));
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        for (size_t i = 0; i < ARRAY_SIZE(accel_text); i++) {
            ble_format_signed_fixed_1(accel_text[i], sizeof(accel_text[i]),
                                      accel_centi[i], 10);
            ble_format_signed_fixed_1(gyro_text[i], sizeof(gyro_text[i]),
                                      gyro_centi[i], 10);
        }

        snprintf(text, sizeof(text),
                 "ACC %s %s %s | GYR %s %s %s",
                 accel_text[0], accel_text[1], accel_text[2],
                 gyro_text[0], gyro_text[1], gyro_text[2]);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

static ssize_t read_mag_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    char magn_text[3][16];
    int16_t magn_milli[3];
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = mag_text_state.has_value;
    memcpy(magn_milli, mag_text_state.magn_milli, sizeof(magn_milli));
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        for (size_t i = 0; i < ARRAY_SIZE(magn_text); i++) {
            ble_format_signed_fixed_1(magn_text[i], sizeof(magn_text[i]),
                                      magn_milli[i], 100);
        }

        snprintf(text, sizeof(text), "MAG %s %s %s",
                 magn_text[0], magn_text[1], magn_text[2]);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

static ssize_t read_steps_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    uint32_t step_count;
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = steps_text_state.has_value;
    step_count = steps_text_state.step_count;
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        snprintf(text, sizeof(text), "STEPS %lu", (unsigned long)step_count);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

static ssize_t read_compass_text(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                 void *buf, uint16_t len, uint16_t offset)
{
    char text[BLE_READABLE_TEXT_MAX_LEN];
    char heading_text[16];
    uint16_t heading_centideg;
    bool has_value;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    has_value = compass_text_state.has_value;
    heading_centideg = compass_text_state.heading_centideg;
    k_mutex_unlock(&mtx_ble);

    if (!has_value) {
        snprintf(text, sizeof(text), "N/A");
    } else {
        ble_format_signed_fixed_1(heading_text, sizeof(heading_text),
                                  heading_centideg, 10);
        snprintf(text, sizeof(text), "HEADING %s deg", heading_text);
    }

    return ble_read_text_value(conn, attr, buf, len, offset, text);
}

/* Time Write Callback */
static ssize_t write_time(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
    struct time_sync_payload payload;
    char addr[BT_ADDR_LE_STR_LEN];
    const bool payload_valid = ble_decode_time_sync_payload(buf, len, &payload);

    ARG_UNUSED(attr);
    ARG_UNUSED(flags);

    switch (ble_policy_validate_time_write(offset, payload_valid)) {
    case BLE_POLICY_TIME_WRITE_INVALID_OFFSET:
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    case BLE_POLICY_TIME_WRITE_INVALID_PAYLOAD:
        LOG_WRN("Invalid BLE time payload from %s",
                ble_log_conn_addr(conn, addr, sizeof(addr)));
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    case BLE_POLICY_TIME_WRITE_OK:
    default:
        break;
    }

    ble_store_time_sync_payload(&payload);

    LOG_INF("Time received via BLE from %s: %u (offset=%d, sec=%u)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            payload.unix_utc_s, payload.utc_offset_min,
            (unsigned int)bt_conn_get_security(conn));

    if (time_update_callback) {
        time_update_callback(&payload);
    }

    return len;
}

/* GATT Service Definition */
BT_GATT_SERVICE_DEFINE(sensor_svc,
    BT_GATT_PRIMARY_SERVICE(&sensor_service_uuid),

    /* Environmental Data (Temp + Humidity) — Read + Notify */
    BT_GATT_CHARACTERISTIC(&env_data_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_env, NULL, NULL),
    BT_GATT_CCC(env_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Pressure — Read + Notify */
    BT_GATT_CHARACTERISTIC(&pressure_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_press, NULL, NULL),
    BT_GATT_CCC(press_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Motion Data (Accel + Gyro) — Read + Notify */
    BT_GATT_CHARACTERISTIC(&motion_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_motion, NULL, NULL),
    BT_GATT_CCC(motion_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Magnetometer — Read + Notify */
    BT_GATT_CHARACTERISTIC(&mag_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_mag, NULL, NULL),
    BT_GATT_CCC(mag_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Pedometer (Step Count) — Read + Notify */
    BT_GATT_CHARACTERISTIC(&steps_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_steps, NULL, NULL),
    BT_GATT_CCC(steps_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Compass Heading — Read + Notify */
    BT_GATT_CHARACTERISTIC(&compass_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ,
                           read_compass, NULL, NULL),
    BT_GATT_CCC(compass_ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Time (Write Only) */
    BT_GATT_CHARACTERISTIC(&time_uuid.uuid,
                           BT_GATT_CHRC_WRITE,
                           BT_GATT_PERM_WRITE_ENCRYPT,
                           NULL, write_time, NULL),
);

BT_GATT_SERVICE_DEFINE(sensor_readable_svc,
    BT_GATT_PRIMARY_SERVICE(&sensor_readable_service_uuid),

    BT_GATT_CHARACTERISTIC(&env_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_env_text, NULL, NULL),
    BT_GATT_CUD(env_text_cud, BT_GATT_PERM_READ),

    BT_GATT_CHARACTERISTIC(&pressure_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_press_text, NULL, NULL),
    BT_GATT_CUD(pressure_text_cud, BT_GATT_PERM_READ),

    BT_GATT_CHARACTERISTIC(&motion_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_motion_text, NULL, NULL),
    BT_GATT_CUD(motion_text_cud, BT_GATT_PERM_READ),

    BT_GATT_CHARACTERISTIC(&mag_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_mag_text, NULL, NULL),
    BT_GATT_CUD(mag_text_cud, BT_GATT_PERM_READ),

    BT_GATT_CHARACTERISTIC(&steps_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_steps_text, NULL, NULL),
    BT_GATT_CUD(steps_text_cud, BT_GATT_PERM_READ),

    BT_GATT_CHARACTERISTIC(&compass_text_uuid.uuid,
                           BT_GATT_CHRC_READ,
                           BT_GATT_PERM_READ,
                           read_compass_text, NULL, NULL),
    BT_GATT_CUD(compass_text_cud, BT_GATT_PERM_READ),
);

/* GATT layout: [0]=svc,
 * [1]=env_char, [2]=env_val, [3]=env_ccc,
 * [4]=press_char, [5]=press_val, [6]=press_ccc,
 * [7]=motion_char, [8]=motion_val, [9]=motion_ccc,
 * [10]=mag_char, [11]=mag_val, [12]=mag_ccc,
 * [13]=steps_char, [14]=steps_val, [15]=steps_ccc,
 * [16]=compass_char, [17]=compass_val, [18]=compass_ccc,
 * [19]=time_char, [20]=time_val
 */
#define ATTR_ENV_VAL     2
#define ATTR_PRESS_VAL   5
#define ATTR_MOTION_VAL  8
#define ATTR_MAG_VAL     11
#define ATTR_STEPS_VAL   14
#define ATTR_COMPASS_VAL 17

/* Advertising data */
static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_SENSOR_SERVICE_VAL),
};

static const struct bt_data sd[] = {
    BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static int ble_start_advertising(const char *reason)
{
    int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad),
                              sd, ARRAY_SIZE(sd));

    if (err == -EALREADY) {
        LOG_INF("Advertising already running (%s)", reason);
        return 0;
    }

    if (err) {
        LOG_ERR("Advertising start failed (%s, err %d)", reason, err);
        return err;
    }

    LOG_INF("Advertising started as '%s' (%s)", CONFIG_BT_DEVICE_NAME, reason);
    return 0;
}

static int ble_request_link_security(struct bt_conn *conn, const char *reason)
{
    char addr[BT_ADDR_LE_STR_LEN];
    bt_security_t current_level;
    int err;

    if (conn == NULL) {
        return -EINVAL;
    }

    current_level = bt_conn_get_security(conn);
    if (!ble_policy_requires_security_level((uint8_t)current_level,
                                            (uint8_t)BLE_REQUIRED_SECURITY_LEVEL)) {
        return 0;
    }

    err = bt_conn_set_security(conn, BLE_REQUIRED_SECURITY_LEVEL);
    if (err == 0) {
        LOG_INF("Requested BLE security level %u for %s (%s)",
                (unsigned int)BLE_REQUIRED_SECURITY_LEVEL,
                ble_log_conn_addr(conn, addr, sizeof(addr)),
                reason);
    } else if (err != -EALREADY && err != -EBUSY) {
        LOG_WRN("BLE security request failed for %s (%s, err %d)",
                ble_log_conn_addr(conn, addr, sizeof(addr)),
                reason, err);
    }

    return err;
}

static void ble_recover_stale_bond(struct bt_conn *conn, enum bt_security_err reason)
{
    const bt_addr_le_t *peer;
    char addr[BT_ADDR_LE_STR_LEN];
    int err;

    if (conn == NULL) {
        return;
    }

    if (!ble_policy_should_recover_stale_bond((int)reason)) {
        return;
    }

    peer = bt_conn_get_dst(conn);
    if (peer == NULL) {
        return;
    }

    err = bt_unpair(BT_ID_DEFAULT, peer);
    if (err == 0) {
        LOG_WRN("Removed stale local BLE bond for %s after pairing failure",
                ble_log_addr(peer, addr, sizeof(addr)));
    } else if (err != -ENOENT) {
        LOG_WRN("Failed to remove stale local BLE bond for %s (err %d)",
                ble_log_addr(peer, addr, sizeof(addr)), err);
    }

    err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Failed to disconnect %s after pairing failure (err %d)",
                ble_log_addr(peer, addr, sizeof(addr)), err);
    }
}

/* Connection callbacks */
static void connected(struct bt_conn *conn, uint8_t err)
{
    char addr[BT_ADDR_LE_STR_LEN];

    if (err) {
        LOG_ERR("Connection failed with %s (status 0x%02x %s)",
                ble_log_conn_addr(conn, addr, sizeof(addr)),
                err, bt_hci_err_to_str(err));
        return;
    }

    k_mutex_lock(&mtx_ble, K_FOREVER);
    if (current_conn != NULL) {
        bt_conn_unref(current_conn);
        current_conn = NULL;
    }
    current_conn = bt_conn_ref(conn);
    k_mutex_unlock(&mtx_ble);

    LOG_INF("BLE connected: %s (bondable=%d, sec=%u, bonds=%u)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            bt_get_bondable(),
            (unsigned int)bt_conn_get_security(conn),
            (unsigned int)ble_count_bonds());

    (void)ble_request_link_security(conn, "connect");
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_INF("BLE disconnected: %s (reason 0x%02x %s)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            reason, bt_hci_err_to_str(reason));

    k_mutex_lock(&mtx_ble, K_FOREVER);
    if (current_conn) {
        bt_conn_unref(current_conn);
        current_conn = NULL;
    }

    notify_env_enabled = false;
    notify_press_enabled = false;
    notify_motion_enabled = false;
    notify_mag_enabled = false;
    notify_steps_enabled = false;
    notify_compass_enabled = false;
    k_mutex_unlock(&mtx_ble);

    (void)ble_start_advertising("disconnect");
}

static void security_changed(struct bt_conn *conn, bt_security_t level,
                             enum bt_security_err err)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_INF("BLE security changed: %s -> level %u (%s)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            (unsigned int)level,
            err == BT_SECURITY_ERR_SUCCESS ? "ok" : bt_security_err_to_str(err));

    if (err != BT_SECURITY_ERR_SUCCESS) {
        LOG_WRN("BLE security failure on %s: %d %s",
                ble_log_conn_addr(conn, addr, sizeof(addr)),
                err, bt_security_err_to_str(err));
    }
}

static void auth_cancel(struct bt_conn *conn)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_WRN("BLE pairing cancelled: %s",
            ble_log_conn_addr(conn, addr, sizeof(addr)));
}

static void pairing_complete(struct bt_conn *conn, bool bonded)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_INF("BLE pairing complete: %s (bonded=%d, sec=%u)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            bonded,
            (unsigned int)bt_conn_get_security(conn));
}

static void pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_WRN("BLE pairing failed: %s (reason=%d %s)",
            ble_log_conn_addr(conn, addr, sizeof(addr)),
            reason, bt_security_err_to_str(reason));

    ble_recover_stale_bond(conn, reason);
}

static void bond_deleted(uint8_t id, const bt_addr_le_t *peer)
{
    char addr[BT_ADDR_LE_STR_LEN];

    LOG_INF("BLE bond deleted: id=%u peer=%s",
            (unsigned int)id,
            ble_log_addr(peer, addr, sizeof(addr)));
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = connected,
    .disconnected = disconnected,
    .security_changed = security_changed,
};

static struct bt_conn_auth_cb conn_auth_callbacks = {
    .cancel = auth_cancel,
};

static struct bt_conn_auth_info_cb conn_auth_info_callbacks = {
    .pairing_complete = pairing_complete,
    .pairing_failed = pairing_failed,
    .bond_deleted = bond_deleted,
};

int ble_init(ble_time_update_cb_t time_cb)
{
    int err;

    LOG_INF("Initializing BLE...");

    time_update_callback = time_cb;

    err = bt_enable(NULL);
    if (err) {
        LOG_ERR("Bluetooth init failed (err %d)", err);
        return err;
    }

    if (IS_ENABLED(CONFIG_BT_SMP)) {
        err = bt_conn_auth_cb_register(&conn_auth_callbacks);
        if (err) {
            LOG_ERR("BLE auth callback registration failed (err %d)", err);
            return err;
        }

        err = bt_conn_auth_info_cb_register(&conn_auth_info_callbacks);
        if (err) {
            LOG_ERR("BLE auth-info callback registration failed (err %d)", err);
            return err;
        }
    }

    bt_set_bondable(true);

    if (IS_ENABLED(CONFIG_BT_SETTINGS)) {
        err = settings_load_subtree("bt");
        if (err) {
            LOG_WRN("BLE settings load failed (err %d)", err);
        } else {
            LOG_INF("BLE settings loaded (bonds=%u)",
                    (unsigned int)ble_count_bonds());
        }
    }

    if (IS_ENABLED(CONFIG_APP_BLE_CLEAR_BONDS_ON_BOOT)) {
        ble_clear_bonds_on_boot();
        LOG_INF("BLE bonds after clear: %u", (unsigned int)ble_count_bonds());
    }

    LOG_INF("Bluetooth initialized");

    return ble_start_advertising("init");
}

void ble_update_env_data(int16_t temp, uint16_t hum)
{
    struct bt_conn *conn;

    env_data[0] = temp & 0xFF;
    env_data[1] = (temp >> 8) & 0xFF;
    env_data[2] = hum & 0xFF;
    env_data[3] = (hum >> 8) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    env_text_state.has_value = true;
    env_text_state.temp_centi = temp;
    env_text_state.hum_centi = hum;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_env_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_ENV_VAL], env_data, sizeof(env_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Env notify failed: %d", err);
    }
}

void ble_update_pressure(uint32_t press)
{
    struct bt_conn *conn;

    press_data[0] = press & 0xFF;
    press_data[1] = (press >> 8) & 0xFF;
    press_data[2] = (press >> 16) & 0xFF;
    press_data[3] = (press >> 24) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    pressure_text_state.has_value = true;
    pressure_text_state.pressure_milli_kpa = press;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_press_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_PRESS_VAL], press_data, sizeof(press_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Pressure notify failed: %d", err);
    }
}

void ble_update_motion_data(int16_t ax, int16_t ay, int16_t az,
                            int16_t gx, int16_t gy, int16_t gz)
{
    struct bt_conn *conn;

    motion_data[0] = ax & 0xFF;
    motion_data[1] = (ax >> 8) & 0xFF;
    motion_data[2] = ay & 0xFF;
    motion_data[3] = (ay >> 8) & 0xFF;
    motion_data[4] = az & 0xFF;
    motion_data[5] = (az >> 8) & 0xFF;
    motion_data[6] = gx & 0xFF;
    motion_data[7] = (gx >> 8) & 0xFF;
    motion_data[8] = gy & 0xFF;
    motion_data[9] = (gy >> 8) & 0xFF;
    motion_data[10] = gz & 0xFF;
    motion_data[11] = (gz >> 8) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    motion_text_state.has_value = true;
    motion_text_state.accel_centi[0] = ax;
    motion_text_state.accel_centi[1] = ay;
    motion_text_state.accel_centi[2] = az;
    motion_text_state.gyro_centi[0] = gx;
    motion_text_state.gyro_centi[1] = gy;
    motion_text_state.gyro_centi[2] = gz;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_motion_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_MOTION_VAL], motion_data, sizeof(motion_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Motion notify failed: %d", err);
    }
}

void ble_update_magnetometer(int16_t mx, int16_t my, int16_t mz)
{
    struct bt_conn *conn;

    mag_data[0] = mx & 0xFF;
    mag_data[1] = (mx >> 8) & 0xFF;
    mag_data[2] = my & 0xFF;
    mag_data[3] = (my >> 8) & 0xFF;
    mag_data[4] = mz & 0xFF;
    mag_data[5] = (mz >> 8) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    mag_text_state.has_value = true;
    mag_text_state.magn_milli[0] = mx;
    mag_text_state.magn_milli[1] = my;
    mag_text_state.magn_milli[2] = mz;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_mag_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_MAG_VAL], mag_data, sizeof(mag_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Mag notify failed: %d", err);
    }
}

void ble_update_compass(uint16_t heading_centideg)
{
    struct bt_conn *conn;

    compass_data[0] = heading_centideg & 0xFF;
    compass_data[1] = (heading_centideg >> 8) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    compass_text_state.has_value = true;
    compass_text_state.heading_centideg = heading_centideg;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_compass_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_COMPASS_VAL], compass_data, sizeof(compass_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Compass notify failed: %d", err);
    }
}

void ble_update_steps(uint32_t step_count)
{
    struct bt_conn *conn;

    steps_data[0] = step_count & 0xFF;
    steps_data[1] = (step_count >> 8) & 0xFF;
    steps_data[2] = (step_count >> 16) & 0xFF;
    steps_data[3] = (step_count >> 24) & 0xFF;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    steps_text_state.has_value = true;
    steps_text_state.step_count = step_count;
    k_mutex_unlock(&mtx_ble);

    conn = ble_ref_notify_conn(&notify_steps_enabled);
    if (conn == NULL) {
        return;
    }

    int err = bt_gatt_notify(conn, &sensor_svc.attrs[ATTR_STEPS_VAL], steps_data, sizeof(steps_data));
    bt_conn_unref(conn);
    if (err && err != -ENOTCONN) {
        LOG_WRN("Steps notify failed: %d", err);
    }
}

bool ble_is_connected(void)
{
    bool connected;

    k_mutex_lock(&mtx_ble, K_FOREVER);
    connected = (current_conn != NULL);
    k_mutex_unlock(&mtx_ble);

    return connected;
}

bool ble_get_last_time_sync_payload(struct time_sync_payload *out)
{
    bool valid;

    if (out == NULL) {
        return false;
    }

    k_mutex_lock(&mtx_ble, K_FOREVER);
    valid = last_time_sync_payload_valid;
    if (valid) {
        *out = last_time_sync_payload;
    }
    k_mutex_unlock(&mtx_ble);

    return valid;
}
