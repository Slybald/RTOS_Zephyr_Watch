/* Pedometer core — SPDX-License-Identifier: Apache-2.0 */

#include "sensors/pedometer.h"

#include <math.h>
#include <stddef.h>

void pedometer_init(struct pedometer_state *state)
{
    if (state == NULL) {
        return;
    }

    state->baseline_mag = 0.0f;
    state->filtered_dynamic = 0.0f;
    state->initialized = false;
    state->above_threshold = false;
    state->last_step_ms = -PEDOMETER_REFRACTORY_MS;
}

bool pedometer_process_sample(struct pedometer_state *state,
                              float ax, float ay, float az,
                              int64_t sample_time_ms)
{
    float magnitude;
    float dynamic;

    if (state == NULL) {
        return false;
    }

    magnitude = sqrtf(ax * ax + ay * ay + az * az);

    if (!state->initialized) {
        state->baseline_mag = magnitude;
        state->filtered_dynamic = 0.0f;
        state->initialized = true;
        return false;
    }

    state->baseline_mag += (magnitude - state->baseline_mag) * PEDOMETER_BASELINE_ALPHA;
    dynamic = magnitude - state->baseline_mag;
    state->filtered_dynamic +=
        (dynamic - state->filtered_dynamic) * PEDOMETER_DYNAMIC_ALPHA;

    if (!state->above_threshold && state->filtered_dynamic >= PEDOMETER_HIGH_THRESHOLD) {
        if ((sample_time_ms - state->last_step_ms) >= PEDOMETER_REFRACTORY_MS) {
            state->above_threshold = true;
        }
    } else if (state->above_threshold &&
               state->filtered_dynamic <= PEDOMETER_LOW_THRESHOLD) {
        state->above_threshold = false;
        state->last_step_ms = sample_time_ms;
        return true;
    }

    return false;
}
