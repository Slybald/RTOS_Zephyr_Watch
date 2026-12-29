#include <assert.h>
#include <math.h>
#include <stdbool.h>

#include "control/controller_policy.h"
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

/* 60 s de marche synthétique à 1,8 pas/s, échantillonnée à la période donnée. */
static int count_walking_steps(int interval_ms)
{
    struct pedometer_state state;
    int steps = 0;

    pedometer_init(&state);

    for (int t = 0; t < 60000; t += interval_ms) {
        const float az = 9.81f + 3.0f * sinf(6.2831853f * 1.8f * (float)t / 1000.0f);

        steps += pedometer_process_sample(&state, 0.0f, 0.0f, az, t);
    }

    return steps;
}

static void test_pedometer_counts_walking_at_controller_cadences(void)
{
    /* 108 pas attendus, tolérance 10 % */
    const int active = count_walking_steps(SENSOR_READ_INTERVAL_ACTIVE_MS);
    const int idle = count_walking_steps(SENSOR_READ_INTERVAL_IDLE_MS);

    assert(active >= 97 && active <= 119);
    assert(idle >= 97 && idle <= 119);
}

void test_sensors_suite(void)
{
    test_pedometer_counts_walking_at_controller_cadences();
    test_pedometer_step_detection();
    test_pedometer_vertical_motion_sensitivity();
}
