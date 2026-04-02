#include <assert.h>

#include "ble/ble_policy.h"
#include "control/checkpoint_policy.h"
#include "control/controller_runtime_policy.h"
#include "storage/storage_migration.h"
#include "storage/storage_policy.h"
#include "time/time_restore_policy.h"
#include "test_suite.h"

static void test_boot_restore_sequence_prefers_rtc(void)
{
    struct time_restore_policy_decision decision =
        time_restore_policy_select(true, 1775046814U, 1775046000U);

    assert(checkpoint_policy_restore_source(true, true) == TIME_SOURCE_RTC);
    assert(decision.synced);
    assert(decision.source == TIME_SOURCE_RTC);
    assert(decision.timestamp == 1775046814U);
}

static void test_sleep_manual_time_sequence(void)
{
    struct controller_runtime_plan plan =
        controller_runtime_plan_event(STATE_SLEEP, EVT_MANUAL_TIME_SET);
    struct civil_datetime manual = {
        .year = 2026,
        .month = 4,
        .day = 2,
        .hour = 12,
        .minute = 0,
        .second = 17,
    };

    assert(plan.next_state == STATE_IDLE);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP) != 0U);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME) != 0U);
    assert(time_restore_policy_validate_manual_local(&manual));
}

static void test_checkpoint_storage_sequence(void)
{
    struct checkpoint_policy_state checkpoint;
    struct storage_policy_actions actions;

    checkpoint_policy_init(&checkpoint, 7U, 1000);
    assert(checkpoint_policy_should_run(&checkpoint, 61000));
    assert(checkpoint_policy_should_save_steps(&checkpoint, 8U));

    actions = storage_policy_plan(true, 2U, 2U, 0U, STORAGE_STATUS_STEPS);
    assert(actions.self_heal_mask == STORAGE_STATUS_STEPS);
}

static void test_ble_security_recovery_sequence(void)
{
    assert(ble_policy_requires_security_level(1U, 2U));
    assert(ble_policy_should_recover_stale_bond(BLE_POLICY_SECURITY_AUTH_REQUIREMENT));
    assert(ble_policy_validate_time_write(0U, true) == BLE_POLICY_TIME_WRITE_OK);
}

void test_integration_suite(void)
{
    test_boot_restore_sequence_prefers_rtc();
    test_sleep_manual_time_sequence();
    test_checkpoint_storage_sequence();
    test_ble_security_recovery_sequence();
}
