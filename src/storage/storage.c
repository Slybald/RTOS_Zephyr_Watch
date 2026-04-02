/* NVS Settings Persistence — SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/logging/log.h>

#include "storage/storage.h"
#include "storage/storage_migration.h"
#include "storage/storage_policy.h"

LOG_MODULE_REGISTER(storage, CONFIG_LOG_DEFAULT_LEVEL);

static uint8_t  stored_schema_version = STORAGE_SCHEMA_VERSION;
static uint8_t  stored_theme_index;
static uint32_t stored_daily_steps;
static uint32_t stored_last_sync_utc;
static uint32_t stored_last_known_unix_utc;
static int16_t  stored_utc_offset_min;
static uint32_t stored_last_local_day;
static bool storage_ready;
static struct storage_status_snapshot storage_status;

enum storage_field_id {
    STORAGE_FIELD_THEME = 0,
    STORAGE_FIELD_STEPS,
    STORAGE_FIELD_LAST_SYNC,
    STORAGE_FIELD_LAST_KNOWN_UNIX,
    STORAGE_FIELD_UTC_OFFSET,
    STORAGE_FIELD_LAST_LOCAL_DAY,
    STORAGE_FIELD_COUNT,
};

enum storage_field_origin {
    STORAGE_FIELD_ORIGIN_MISSING = 0,
    STORAGE_FIELD_ORIGIN_CORRUPT,
    STORAGE_FIELD_ORIGIN_LEGACY,
    STORAGE_FIELD_ORIGIN_CANONICAL,
};

static enum storage_field_origin field_origins[STORAGE_FIELD_COUNT];

static uint32_t storage_field_mask(enum storage_field_id field)
{
    switch (field) {
    case STORAGE_FIELD_THEME:
        return STORAGE_STATUS_THEME;
    case STORAGE_FIELD_STEPS:
        return STORAGE_STATUS_STEPS;
    case STORAGE_FIELD_LAST_SYNC:
        return STORAGE_STATUS_LAST_SYNC;
    case STORAGE_FIELD_LAST_KNOWN_UNIX:
        return STORAGE_STATUS_LAST_KNOWN_UTC;
    case STORAGE_FIELD_UTC_OFFSET:
        return STORAGE_STATUS_UTC_OFFSET;
    case STORAGE_FIELD_LAST_LOCAL_DAY:
        return STORAGE_STATUS_LAST_LOCAL_DAY;
    default:
        return 0U;
    }
}

static bool storage_field_is_loaded(enum storage_field_origin origin)
{
    return origin == STORAGE_FIELD_ORIGIN_CANONICAL ||
           origin == STORAGE_FIELD_ORIGIN_LEGACY;
}

static int storage_write_one(const char *key, const void *value, size_t len);

static bool storage_apply_origin(enum storage_field_id field,
                                 enum storage_field_origin new_origin)
{
    enum storage_field_origin current = field_origins[field];

    if (current == STORAGE_FIELD_ORIGIN_CANONICAL &&
        new_origin != STORAGE_FIELD_ORIGIN_CANONICAL) {
        return false;
    }

    field_origins[field] = new_origin;
    return true;
}

static void storage_reset_state(void)
{
    stored_schema_version = STORAGE_SCHEMA_VERSION;
    stored_theme_index = 0U;
    stored_daily_steps = 0U;
    stored_last_sync_utc = 0U;
    stored_last_known_unix_utc = 0U;
    stored_utc_offset_min = 0;
    stored_last_local_day = 0U;
    storage_ready = false;

    memset(field_origins, 0, sizeof(field_origins));
    memset(&storage_status, 0, sizeof(storage_status));
    storage_status.schema_version = STORAGE_SCHEMA_VERSION;
}

static int storage_read_value(size_t len,
                              settings_read_cb read_cb, void *cb_arg,
                              void *dst, size_t dst_len)
{
    ssize_t read_result;

    if (dst == NULL || dst_len == 0U || read_cb == NULL) {
        return -EINVAL;
    }

    if (len > dst_len) {
        return -EOVERFLOW;
    }

    memset(dst, 0, dst_len);
    read_result = read_cb(cb_arg, dst, len);
    if (read_result < 0) {
        return (int)read_result;
    }

    if (!storage_migration_is_complete_read(read_result, len)) {
        return -EIO;
    }

    return 0;
}

static void storage_note_corrupt(enum storage_field_id field, const char *name, size_t len)
{
    storage_apply_origin(field, STORAGE_FIELD_ORIGIN_CORRUPT);
    storage_status.corrupt_mask |= storage_field_mask(field);
    LOG_WRN("Ignoring corrupt storage value for %s (len=%u)", name, (unsigned int)len);
}

static void storage_finalize_status(bool backend_ok)
{
    uint32_t defaults_mask = 0U;
    uint32_t legacy_mask = 0U;
    int field;

    for (field = 0; field < STORAGE_FIELD_COUNT; field++) {
        const uint32_t mask = storage_field_mask((enum storage_field_id)field);
        const enum storage_field_origin origin = field_origins[field];

        if (origin == STORAGE_FIELD_ORIGIN_LEGACY) {
            legacy_mask |= mask;
        }

        if (!storage_field_is_loaded(origin)) {
            defaults_mask |= mask;
        }
    }

    storage_status.backend_ok = backend_ok;
    storage_status.schema_version = stored_schema_version;
    storage_status.migrated_legacy_mask = legacy_mask;
    storage_status.defaults_mask = defaults_mask;
    storage_status.migration_state = storage_migration_classify(
        backend_ok, legacy_mask, defaults_mask);
}

static void storage_rewrite_canonical_values(uint32_t rewrite_mask)
{
    if ((rewrite_mask & STORAGE_STATUS_THEME) != 0U) {
        (void)storage_write_one("watch/theme_index",
                                &stored_theme_index,
                                sizeof(stored_theme_index));
    }
    if ((rewrite_mask & STORAGE_STATUS_STEPS) != 0U) {
        (void)storage_write_one("watch/daily_steps",
                                &stored_daily_steps,
                                sizeof(stored_daily_steps));
    }
    if ((rewrite_mask & STORAGE_STATUS_LAST_SYNC) != 0U) {
        (void)storage_write_one("watch/last_sync_utc",
                                &stored_last_sync_utc,
                                sizeof(stored_last_sync_utc));
    }
    if ((rewrite_mask & STORAGE_STATUS_LAST_KNOWN_UTC) != 0U) {
        (void)storage_write_one("watch/last_known_unix_utc",
                                &stored_last_known_unix_utc,
                                sizeof(stored_last_known_unix_utc));
    }
    if ((rewrite_mask & STORAGE_STATUS_UTC_OFFSET) != 0U) {
        (void)storage_write_one("watch/utc_offset_min",
                                &stored_utc_offset_min,
                                sizeof(stored_utc_offset_min));
    }
    if ((rewrite_mask & STORAGE_STATUS_LAST_LOCAL_DAY) != 0U) {
        (void)storage_write_one("watch/last_local_day",
                                &stored_last_local_day,
                                sizeof(stored_last_local_day));
    }
}

static uint32_t storage_self_heal_corrupt_values(uint32_t self_heal_mask)
{
    uint32_t healed_mask = 0U;
    int err;

    if (self_heal_mask == 0U) {
        return 0U;
    }

    if ((self_heal_mask & STORAGE_STATUS_THEME) != 0U) {
        err = storage_write_one("watch/theme_index",
                                &stored_theme_index,
                                sizeof(stored_theme_index));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_THEME;
        }
    }
    if ((self_heal_mask & STORAGE_STATUS_STEPS) != 0U) {
        err = storage_write_one("watch/daily_steps",
                                &stored_daily_steps,
                                sizeof(stored_daily_steps));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_STEPS;
        }
    }
    if ((self_heal_mask & STORAGE_STATUS_LAST_SYNC) != 0U) {
        err = storage_write_one("watch/last_sync_utc",
                                &stored_last_sync_utc,
                                sizeof(stored_last_sync_utc));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_LAST_SYNC;
        }
    }
    if ((self_heal_mask & STORAGE_STATUS_LAST_KNOWN_UTC) != 0U) {
        err = storage_write_one("watch/last_known_unix_utc",
                                &stored_last_known_unix_utc,
                                sizeof(stored_last_known_unix_utc));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_LAST_KNOWN_UTC;
        }
    }
    if ((self_heal_mask & STORAGE_STATUS_UTC_OFFSET) != 0U) {
        err = storage_write_one("watch/utc_offset_min",
                                &stored_utc_offset_min,
                                sizeof(stored_utc_offset_min));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_UTC_OFFSET;
        }
    }
    if ((self_heal_mask & STORAGE_STATUS_LAST_LOCAL_DAY) != 0U) {
        err = storage_write_one("watch/last_local_day",
                                &stored_last_local_day,
                                sizeof(stored_last_local_day));
        if (err == 0) {
            healed_mask |= STORAGE_STATUS_LAST_LOCAL_DAY;
        }
    }

    if (healed_mask != 0U) {
        storage_status.corrupt_mask &= ~healed_mask;
        LOG_INF("Storage self-healed corrupt defaults (mask=0x%08lx)",
                (unsigned long)healed_mask);
    }

    return healed_mask;
}

static int storage_set(const char *name, size_t len,
                       settings_read_cb read_cb, void *cb_arg)
{
    uint8_t raw[4];
    enum storage_decode_state decode_state;

    if (!strcmp(name, "schema_version")) {
        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            LOG_WRN("Ignoring unreadable schema_version");
            return 0;
        }
        if (storage_migration_decode_u8(raw, len, &stored_schema_version, &decode_state)) {
            return 0;
        }
        LOG_WRN("Ignoring corrupt schema_version (len=%u)", (unsigned int)len);
        return 0;
    }
    if (!strcmp(name, "theme_index") || !strcmp(name, "theme")) {
        const bool key_is_legacy = !strcmp(name, "theme");

        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_THEME, name, len);
            return 0;
        }
        if (!storage_migration_decode_u8(raw, len, &stored_theme_index, &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_THEME, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_THEME,
                                 (key_is_legacy || decode_state == STORAGE_DECODE_LEGACY)
                                     ? STORAGE_FIELD_ORIGIN_LEGACY
                                     : STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_THEME;
        }
        return 0;
    }
    if (!strcmp(name, "daily_steps") || !strcmp(name, "steps")) {
        const bool key_is_legacy = !strcmp(name, "steps");

        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_STEPS, name, len);
            return 0;
        }
        if (!storage_migration_decode_u32(raw, len, &stored_daily_steps, &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_STEPS, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_STEPS,
                                 key_is_legacy
                                     ? STORAGE_FIELD_ORIGIN_LEGACY
                                     : STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_STEPS;
        }
        return 0;
    }
    if (!strcmp(name, "last_sync_utc") || !strcmp(name, "sync")) {
        const bool key_is_legacy = !strcmp(name, "sync");

        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_LAST_SYNC, name, len);
            return 0;
        }
        if (!storage_migration_decode_u32(raw, len, &stored_last_sync_utc, &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_LAST_SYNC, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_LAST_SYNC,
                                 key_is_legacy
                                     ? STORAGE_FIELD_ORIGIN_LEGACY
                                     : STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_LAST_SYNC;
        }
        return 0;
    }
    if (!strcmp(name, "last_known_unix_utc")) {
        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_LAST_KNOWN_UNIX, name, len);
            return 0;
        }
        if (!storage_migration_decode_u32(raw,
                                          len,
                                          &stored_last_known_unix_utc,
                                          &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_LAST_KNOWN_UNIX, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_LAST_KNOWN_UNIX,
                                 STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_LAST_KNOWN_UTC;
        }
        return 0;
    }
    if (!strcmp(name, "utc_offset_min") || !strcmp(name, "offset")) {
        const bool key_is_legacy = !strcmp(name, "offset");

        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_UTC_OFFSET, name, len);
            return 0;
        }
        if (!storage_migration_decode_i16(raw, len, &stored_utc_offset_min, &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_UTC_OFFSET, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_UTC_OFFSET,
                                 (key_is_legacy || decode_state == STORAGE_DECODE_LEGACY)
                                     ? STORAGE_FIELD_ORIGIN_LEGACY
                                     : STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_UTC_OFFSET;
        }
        return 0;
    }
    if (!strcmp(name, "last_local_day") || !strcmp(name, "day")) {
        const bool key_is_legacy = !strcmp(name, "day");

        if (storage_read_value(len, read_cb, cb_arg, raw, sizeof(raw)) != 0) {
            storage_note_corrupt(STORAGE_FIELD_LAST_LOCAL_DAY, name, len);
            return 0;
        }
        if (!storage_migration_decode_u32(raw, len, &stored_last_local_day, &decode_state)) {
            storage_note_corrupt(STORAGE_FIELD_LAST_LOCAL_DAY, name, len);
            return 0;
        }
        if (storage_apply_origin(STORAGE_FIELD_LAST_LOCAL_DAY,
                                 key_is_legacy
                                     ? STORAGE_FIELD_ORIGIN_LEGACY
                                     : STORAGE_FIELD_ORIGIN_CANONICAL)) {
            storage_status.corrupt_mask &= ~STORAGE_STATUS_LAST_LOCAL_DAY;
        }
        return 0;
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(watch, "watch", NULL, storage_set, NULL, NULL);

static int storage_write_one(const char *key, const void *value, size_t len)
{
    int err = settings_save_one(key, value, len);

    if (err) {
        storage_ready = false;
        storage_status.backend_ok = false;
        storage_status.migration_state = STORAGE_MIGRATION_BACKEND_ERROR;
        LOG_ERR("Settings save failed for %s: %d", key, err);
    } else {
        storage_ready = true;
    }

    return err;
}

void storage_init(void)
{
    int err;
    struct storage_policy_actions actions;

    storage_reset_state();

    err = settings_subsys_init();
    if (err) {
        LOG_ERR("Settings init failed: %d", err);
        storage_status.migration_state = STORAGE_MIGRATION_BACKEND_ERROR;
        return;
    }

    err = settings_load();
    if (err) {
        LOG_ERR("Settings load failed: %d", err);
        storage_ready = false;
    } else {
        storage_ready = true;
    }

    storage_finalize_status(storage_ready);
    actions = storage_policy_plan(storage_ready,
                                  stored_schema_version,
                                  STORAGE_SCHEMA_VERSION,
                                  storage_status.migrated_legacy_mask,
                                  storage_status.corrupt_mask);

    if (actions.write_schema_version) {
        stored_schema_version = STORAGE_SCHEMA_VERSION;
        (void)storage_write_one("watch/schema_version",
                                &stored_schema_version,
                                sizeof(stored_schema_version));
    }

    if (actions.rewrite_canonical_mask != 0U) {
        storage_rewrite_canonical_values(actions.rewrite_canonical_mask);
    }

    (void)storage_self_heal_corrupt_values(actions.self_heal_mask);

    storage_status.schema_version = stored_schema_version;

    LOG_INF("Settings loaded (schema=%u, theme=%u, steps=%u, sync=%u, known=%u, offset=%d, day=%u, storage_state=%u)",
            stored_schema_version, stored_theme_index, stored_daily_steps,
            stored_last_sync_utc, stored_last_known_unix_utc,
            stored_utc_offset_min, stored_last_local_day,
            storage_status.migration_state);
}

bool storage_is_ok(void)
{
    return storage_ready;
}

void storage_get_status_snapshot(struct storage_status_snapshot *out)
{
    if (out == NULL) {
        return;
    }

    *out = storage_status;
}

void storage_save_schema_version(uint8_t version)
{
    stored_schema_version = version;
    storage_status.schema_version = version;
    (void)storage_write_one("watch/schema_version",
                            &stored_schema_version,
                            sizeof(stored_schema_version));
}

uint8_t storage_load_schema_version(void)
{
    return stored_schema_version;
}

void storage_save_theme(uint8_t theme_idx)
{
    stored_theme_index = theme_idx;
    (void)storage_write_one("watch/theme_index",
                            &stored_theme_index,
                            sizeof(stored_theme_index));
}

uint8_t storage_load_theme(void)
{
    return stored_theme_index;
}

void storage_save_steps(uint32_t steps)
{
    stored_daily_steps = steps;
    (void)storage_write_one("watch/daily_steps",
                            &stored_daily_steps,
                            sizeof(stored_daily_steps));
}

uint32_t storage_load_steps(void)
{
    return stored_daily_steps;
}

void storage_save_last_sync(uint32_t timestamp)
{
    stored_last_sync_utc = timestamp;
    (void)storage_write_one("watch/last_sync_utc",
                            &stored_last_sync_utc,
                            sizeof(stored_last_sync_utc));
}

uint32_t storage_load_last_sync(void)
{
    return stored_last_sync_utc;
}

void storage_save_last_known_unix(uint32_t timestamp)
{
    stored_last_known_unix_utc = timestamp;
    (void)storage_write_one("watch/last_known_unix_utc",
                            &stored_last_known_unix_utc,
                            sizeof(stored_last_known_unix_utc));
}

uint32_t storage_load_last_known_unix(void)
{
    return stored_last_known_unix_utc;
}

void storage_save_utc_offset_min(int16_t utc_offset_min)
{
    stored_utc_offset_min = utc_offset_min;
    (void)storage_write_one("watch/utc_offset_min",
                            &stored_utc_offset_min,
                            sizeof(stored_utc_offset_min));
}

int16_t storage_load_utc_offset_min(void)
{
    return stored_utc_offset_min;
}

void storage_save_last_local_day(uint32_t day_key)
{
    stored_last_local_day = day_key;
    (void)storage_write_one("watch/last_local_day",
                            &stored_last_local_day,
                            sizeof(stored_last_local_day));
}

uint32_t storage_load_last_local_day(void)
{
    return stored_last_local_day;
}
