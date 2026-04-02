/* Daily step persistence policy — SPDX-License-Identifier: Apache-2.0 */
#ifndef STEP_PERSIST_H
#define STEP_PERSIST_H

#include <stdbool.h>
#include <stdint.h>

#define STEP_PERSIST_DELTA       25U
#define STEP_PERSIST_INTERVAL_MS 60000

struct step_persist_state {
    uint32_t last_saved_steps;
    int64_t last_save_ms;
    uint32_t last_local_day;
};

void step_persist_init(struct step_persist_state *state,
                       uint32_t last_saved_steps,
                       int64_t last_save_ms);
bool step_persist_should_save_on_count(const struct step_persist_state *state,
                                       uint32_t current_steps);
bool step_persist_should_save_on_time(const struct step_persist_state *state,
                                      uint32_t current_steps,
                                      int64_t now_ms);
void step_persist_mark_saved(struct step_persist_state *state,
                             uint32_t current_steps,
                             int64_t now_ms);
bool step_persist_should_reset_day(const struct step_persist_state *state,
                                   uint32_t current_local_day);
void step_persist_mark_day(struct step_persist_state *state,
                           uint32_t current_local_day);

#endif
