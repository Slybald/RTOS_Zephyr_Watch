#include <assert.h>
#include <stdbool.h>

#include "sensors/pedometer.h"
#include "test_suite.h"

static void test_pedometer_step_detection(void)
{
    struct pedometer_state state;
    bool detected = false;

    pedometer_init(&state);

    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 9.8f, 0);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 12.0f, 100);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 13.2f, 200);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 9.9f, 300);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 9.7f, 400);
    detected = pedometer_process_sample(&state, 0.0f, 0.0f, 9.5f, 520);
    assert(detected);

    detected = pedometer_process_sample(&state, 0.0f, 0.0f, 13.5f, 620);
    assert(!detected);
    detected = pedometer_process_sample(&state, 0.0f, 0.0f, 9.6f, 680);
    assert(!detected);
}

static void test_pedometer_vertical_motion_sensitivity(void)
{
    struct pedometer_state state;
    bool detected = false;

    pedometer_init(&state);

    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 9.8f, 0);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 10.6f, 100);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 11.8f, 200);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 10.1f, 300);
    (void)pedometer_process_sample(&state, 0.0f, 0.0f, 9.7f, 420);
    detected = pedometer_process_sample(&state, 0.0f, 0.0f, 9.4f, 520);
    assert(detected);
}

void test_sensors_suite(void)
{
    test_pedometer_step_detection();
    test_pedometer_vertical_motion_sensitivity();
}
