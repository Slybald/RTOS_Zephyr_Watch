#include <assert.h>

#include "control/checkpoint_policy.h"
#include "control/controller_policy.h"
#include "control/controller_runtime_policy.h"
#include "test_suite.h"

static void test_controller_power_policy(void)
{
    assert(controller_policy_next_profile(1000, 1000, false) == CONTROLLER_POWER_ACTIVE);
    assert(controller_policy_next_profile(31000, 0, false) == CONTROLLER_POWER_IDLE);
    assert(controller_policy_next_profile(120000, 0, false) == CONTROLLER_POWER_SLEEP);
    assert(controller_policy_next_profile(999999, 0, true) == CONTROLLER_POWER_ACTIVE);
}

static void test_checkpoint_policy_interval_and_step_dirty_tracking(void)
{
    struct checkpoint_policy_state state;

    checkpoint_policy_init(&state, 12U, 1000);
    assert(!checkpoint_policy_should_run(&state, 60999));
    assert(checkpoint_policy_should_run(&state, 61000));

    assert(!checkpoint_policy_should_save_steps(&state, 12U));
    assert(checkpoint_policy_should_save_steps(&state, 13U));

    checkpoint_policy_mark_steps_saved(&state, 13U);
    assert(!checkpoint_policy_should_save_steps(&state, 13U));

    checkpoint_policy_mark_run(&state, 13U, 61000);
    assert(!checkpoint_policy_should_run(&state, 120999));
    assert(checkpoint_policy_should_run(&state, 121000));
}

static void test_checkpoint_policy_restore_source(void)
{
    assert(checkpoint_policy_restore_source(true, true) == TIME_SOURCE_RTC);
    assert(checkpoint_policy_restore_source(false, true) ==
           TIME_SOURCE_CHECKPOINT);
    assert(checkpoint_policy_restore_source(false, false) == TIME_SOURCE_NONE);
}

static void test_controller_runtime_plan_idle_active_sleep(void)
{
    struct controller_runtime_plan plan =
        controller_runtime_plan_event(STATE_IDLE, EVT_TICK_SENSORS);

    assert(plan.next_state == STATE_ACTIVE);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_START_SENSOR_READ) != 0U);

    plan = controller_runtime_plan_event(STATE_ACTIVE, EVT_SENSOR_DATA_READY);
    assert(plan.next_state == STATE_IDLE);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_PROCESS_SENSOR_DATA) != 0U);

    plan = controller_runtime_plan_event(STATE_SLEEP, EVT_TOUCH_WAKE);
    assert(plan.next_state == STATE_IDLE);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP) != 0U);
    assert(plan.wake_reason == CONTROLLER_RUNTIME_WAKE_TOUCH);

    plan = controller_runtime_plan_event(STATE_SLEEP, EVT_BLE_TIME_SYNC);
    assert(plan.next_state == STATE_SLEEP);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_APPLY_BLE_TIME_SYNC) != 0U);

    plan = controller_runtime_plan_event(STATE_SLEEP, EVT_MANUAL_TIME_SET);
    assert(plan.next_state == STATE_IDLE);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_WAKE_FROM_SLEEP) != 0U);
    assert((plan.effects & CONTROLLER_RUNTIME_EFFECT_APPLY_MANUAL_TIME) != 0U);
    assert(plan.wake_reason == CONTROLLER_RUNTIME_WAKE_MANUAL_TIME);
}

static void test_controller_runtime_plan_init_reprocess(void)
{
    struct controller_runtime_plan plan =
        controller_runtime_plan_event(STATE_INIT, EVT_TICK_TIME);

    assert(plan.next_state == STATE_IDLE);
    assert(plan.reprocess_in_idle);
    assert(plan.effects == CONTROLLER_RUNTIME_EFFECT_NONE);
}

void test_control_suite(void)
{
    test_controller_power_policy();
    test_checkpoint_policy_interval_and_step_dirty_tracking();
    test_checkpoint_policy_restore_source();
    test_controller_runtime_plan_idle_active_sleep();
    test_controller_runtime_plan_init_reprocess();
}
