/* Periodic checkpoint policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "control/checkpoint_policy.h"

#include <stddef.h>

void checkpoint_policy_init(struct checkpoint_policy_state *state,
                            uint32_t persisted_steps,
                            int64_t now_ms)
{
    if (state == NULL) {
        return;
    }

    state->last_persisted_steps = persisted_steps;
    state->last_checkpoint_ms = now_ms;
}

bool checkpoint_policy_should_run(const struct checkpoint_policy_state *state,
                                  int64_t now_ms)
{
    return (state != NULL) &&
           ((now_ms - state->last_checkpoint_ms) >= CHECKPOINT_INTERVAL_MS);
}

bool checkpoint_policy_should_save_steps(const struct checkpoint_policy_state *state,
                                         uint32_t current_steps)
{
    return (state != NULL) && (current_steps != state->last_persisted_steps);
}

void checkpoint_policy_mark_run(struct checkpoint_policy_state *state,
                                uint32_t current_steps,
                                int64_t now_ms)
{
    if (state == NULL) {
        return;
    }

    state->last_persisted_steps = current_steps;
    state->last_checkpoint_ms = now_ms;
}

void checkpoint_policy_mark_steps_saved(struct checkpoint_policy_state *state,
                                        uint32_t current_steps)
{
    if (state == NULL) {
        return;
    }

    state->last_persisted_steps = current_steps;
}

enum time_source checkpoint_policy_restore_source(bool rtc_valid,
                                                  bool checkpoint_available)
{
    if (rtc_valid) {
        return TIME_SOURCE_RTC;
    }

    if (checkpoint_available) {
        return TIME_SOURCE_CHECKPOINT;
    }

    return TIME_SOURCE_NONE;
}
