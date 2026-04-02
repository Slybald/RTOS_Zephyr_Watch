/* Shared application types — SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define MIN_VALID_TIMESTAMP 1704067200U
#define MAX_VALID_TIMESTAMP 4102444800U
#define TIME_SYNC_UTC_OFFSET_MIN (-720)
#define TIME_SYNC_UTC_OFFSET_MAX (840)

enum time_source {
    TIME_SOURCE_NONE = 0,
    TIME_SOURCE_RTC,
    TIME_SOURCE_BLE,
    TIME_SOURCE_CHECKPOINT,
    TIME_SOURCE_MANUAL,
};

enum rtc_health {
    RTC_HEALTH_OK = 0,
    RTC_HEALTH_INVALID,
    RTC_HEALTH_IO_ERROR,
};

enum storage_migration_state {
    STORAGE_MIGRATION_OK = 0,
    STORAGE_MIGRATION_MIGRATED_LEGACY,
    STORAGE_MIGRATION_DEFAULTS_USED,
    STORAGE_MIGRATION_BACKEND_ERROR,
};

enum power_state {
    POWER_STATE_ACTIVE = 0,
    POWER_STATE_IDLE,
    POWER_STATE_SLEEP,
};

enum sensor_domain {
    SENSOR_DOMAIN_ENV = 0,
    SENSOR_DOMAIN_PRESS,
    SENSOR_DOMAIN_MOTION,
    SENSOR_DOMAIN_MAG,
    SENSOR_DOMAIN_COUNT,
};

#define SNAP_VALID_ENV    (1U << 0)
#define SNAP_VALID_PRESS  (1U << 1)
#define SNAP_VALID_MOTION (1U << 2)
#define SNAP_VALID_MAG    (1U << 3)
#define SNAP_VALID_ALL    (SNAP_VALID_ENV | SNAP_VALID_PRESS | \
                           SNAP_VALID_MOTION | SNAP_VALID_MAG)

struct sensor_snapshot {
    float   temperature;      /* °C  (HTS221)                                */
    float   humidity;         /* %   (HTS221)                                */
    float   pressure;         /* kPa (LPS22HH)                               */
    float   accel[3];         /* m/s² x,y,z (LSM6DSO)                        */
    float   gyro[3];          /* dps  x,y,z (LSM6DSO)                        */
    float   magn[3];          /* gauss x,y,z (LIS2MDL)                       */
    uint8_t valid_flags;      /* bitmask: SNAP_VALID_*                        */
};

struct time_sync_payload {
    uint32_t unix_utc_s;
    int16_t utc_offset_min;
};

struct time_status_snapshot {
    bool synced;
    bool rtc_present;
    enum time_source source;
    enum rtc_health rtc_health;
    uint32_t last_sync_utc;
    int16_t utc_offset_min;
    int last_rtc_error;
};

struct sensor_health_snapshot {
    uint8_t ready_mask;
    uint8_t error_mask;
    uint8_t consecutive_failures[SENSOR_DOMAIN_COUNT];
};

struct storage_status_snapshot {
    bool backend_ok;
    enum storage_migration_state migration_state;
    uint8_t schema_version;
    uint32_t migrated_legacy_mask;
    uint32_t defaults_mask;
    uint32_t corrupt_mask;
};

struct system_status_snapshot {
    bool ble_connected;
    bool storage_ok;
    bool time_synced;
    bool rtc_present;
    bool backlight_available;
    uint32_t uptime_s;
    uint32_t last_sync_utc;
    int16_t utc_offset_min;
    int last_rtc_error;
    uint32_t last_local_day;
    uint32_t step_count;
    uint8_t sensor_ready_mask;
    uint8_t sensor_error_mask;
    uint8_t theme_index;
    enum time_source time_source;
    enum rtc_health rtc_health;
    enum power_state power_state;
    struct sensor_snapshot latest_sensors;
    struct storage_status_snapshot storage;
};

struct civil_datetime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
};

#endif
