#include <assert.h>
#include <stdint.h>

#include "storage/storage_migration.h"
#include "storage/storage_policy.h"
#include "test_suite.h"

static void test_storage_decode_u8(void)
{
    const uint8_t canonical[] = { 0x02 };
    const uint8_t legacy[] = { 0x05, 0x00, 0x00, 0x00 };
    const uint8_t corrupt[] = { 0x20, 0x01, 0x00, 0x00 };
    enum storage_decode_state state = STORAGE_DECODE_CORRUPT;
    uint8_t out = 0U;

    assert(storage_migration_decode_u8(canonical, sizeof(canonical), &out, &state));
    assert(out == 2U);
    assert(state == STORAGE_DECODE_OK);

    assert(storage_migration_decode_u8(legacy, sizeof(legacy), &out, &state));
    assert(out == 5U);
    assert(state == STORAGE_DECODE_LEGACY);

    assert(!storage_migration_decode_u8(corrupt, sizeof(corrupt), &out, &state));
    assert(state == STORAGE_DECODE_CORRUPT);
}

static void test_storage_read_result_semantics(void)
{
    assert(storage_migration_is_complete_read(1, 1U));
    assert(storage_migration_is_complete_read(4, 4U));
    assert(!storage_migration_is_complete_read(0, 1U));
    assert(!storage_migration_is_complete_read(1, 4U));
    assert(!storage_migration_is_complete_read(-5, 4U));
}

static void test_storage_decode_u32(void)
{
    const uint8_t value[] = { 0x34, 0x12, 0x00, 0x00 };
    const uint8_t short_value[] = { 0x34, 0x12 };
    enum storage_decode_state state = STORAGE_DECODE_CORRUPT;
    uint32_t out = 0U;

    assert(storage_migration_decode_u32(value, sizeof(value), &out, &state));
    assert(out == 0x1234U);
    assert(state == STORAGE_DECODE_OK);

    assert(!storage_migration_decode_u32(short_value, sizeof(short_value), &out, &state));
    assert(state == STORAGE_DECODE_CORRUPT);
}

static void test_storage_decode_i16(void)
{
    const uint8_t canonical[] = { 0x3C, 0x00 };
    const uint8_t legacy[] = { 0x88, 0xFF, 0xFF, 0xFF };
    const uint8_t corrupt[] = { 0x00, 0x80, 0x00, 0x00 };
    enum storage_decode_state state = STORAGE_DECODE_CORRUPT;
    int16_t out = 0;

    assert(storage_migration_decode_i16(canonical, sizeof(canonical), &out, &state));
    assert(out == 60);
    assert(state == STORAGE_DECODE_OK);

    assert(storage_migration_decode_i16(legacy, sizeof(legacy), &out, &state));
    assert(out == -120);
    assert(state == STORAGE_DECODE_LEGACY);

    assert(!storage_migration_decode_i16(corrupt, sizeof(corrupt), &out, &state));
    assert(state == STORAGE_DECODE_CORRUPT);
}

static void test_storage_migration_classify(void)
{
    assert(storage_migration_classify(true, 0U, 0U) == STORAGE_MIGRATION_OK);
    assert(storage_migration_classify(true, STORAGE_STATUS_THEME, 0U) ==
           STORAGE_MIGRATION_MIGRATED_LEGACY);
    assert(storage_migration_classify(true, 0U, STORAGE_STATUS_STEPS) ==
           STORAGE_MIGRATION_DEFAULTS_USED);
    assert(storage_migration_classify(false, 0U, 0U) ==
           STORAGE_MIGRATION_BACKEND_ERROR);
}

static void test_storage_policy_actions(void)
{
    struct storage_policy_actions actions =
        storage_policy_plan(true,
                            1U,
                            2U,
                            STORAGE_STATUS_THEME | STORAGE_STATUS_LAST_SYNC,
                            STORAGE_STATUS_STEPS | STORAGE_STATUS_LAST_LOCAL_DAY);

    assert(actions.write_schema_version);
    assert(actions.rewrite_canonical_mask ==
           (STORAGE_STATUS_THEME | STORAGE_STATUS_LAST_SYNC));
    assert(actions.self_heal_mask ==
           (STORAGE_STATUS_STEPS | STORAGE_STATUS_LAST_LOCAL_DAY));

    actions = storage_policy_plan(false, 2U, 2U, 0U, STORAGE_STATUS_THEME);
    assert(!actions.write_schema_version);
    assert(actions.rewrite_canonical_mask == 0U);
    assert(actions.self_heal_mask == 0U);
}

void test_storage_suite(void)
{
    test_storage_decode_u8();
    test_storage_read_result_semantics();
    test_storage_decode_u32();
    test_storage_decode_i16();
    test_storage_migration_classify();
    test_storage_policy_actions();
}
