/* Daily step persistence policy — SPDX-License-Identifier: Apache-2.0 */

#include "time/step_persist.h"

#include <stddef.h>

void step_persist_init(struct step_persist_state *state,
                       uint32_t last_saved_steps,
                       int64_t last_save_ms)
{
    if (state == NULL) {
        return;
    }

    state->last_saved_steps = last_saved_steps;
    state->last_save_ms = last_save_ms;
    state->last_local_day = 0U;
}

bool step_persist_should_save_on_count(const struct step_persist_state *state,
                                       uint32_t current_steps)
{
    return (state != NULL) &&
           ((current_steps - state->last_saved_steps) >= STEP_PERSIST_DELTA);
}

bool step_persist_should_save_on_time(const struct step_persist_state *state,
                                      uint32_t current_steps,
                                      int64_t now_ms)
{
    return (state != NULL) &&
           (current_steps != state->last_saved_steps) &&
           ((now_ms - state->last_save_ms) >= STEP_PERSIST_INTERVAL_MS);
}

void step_persist_mark_saved(struct step_persist_state *state,
                             uint32_t current_steps,
                             int64_t now_ms)
{
    if (state == NULL) {
        return;
    }

    state->last_saved_steps = current_steps;
    state->last_save_ms = now_ms;
}

bool step_persist_should_reset_day(const struct step_persist_state *state,
                                   uint32_t current_local_day)
{
    return (state != NULL) &&
           (current_local_day != 0U) &&
           (state->last_local_day != 0U) &&
           (state->last_local_day != current_local_day);
}

void step_persist_mark_day(struct step_persist_state *state,
                           uint32_t current_local_day)
{
    if (state == NULL || current_local_day == 0U) {
        return;
    }

    state->last_local_day = current_local_day;
}
