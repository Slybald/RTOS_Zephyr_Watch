/* Pedometer core — SPDX-License-Identifier: Apache-2.0 */
#ifndef PEDOMETER_H
#define PEDOMETER_H

#include <stdbool.h>
#include <stdint.h>

#define PEDOMETER_BASELINE_ALPHA      0.08f
#define PEDOMETER_DYNAMIC_ALPHA       0.45f
#define PEDOMETER_HIGH_THRESHOLD      0.85f
#define PEDOMETER_LOW_THRESHOLD       0.10f
#define PEDOMETER_REFRACTORY_MS       220

struct pedometer_state {
    float baseline_mag;
    float filtered_dynamic;
    bool initialized;
    bool above_threshold;
    int64_t last_step_ms;
};

void pedometer_init(struct pedometer_state *state);
bool pedometer_process_sample(struct pedometer_state *state,
                              float ax, float ay, float az,
                              int64_t sample_time_ms);

#endif
