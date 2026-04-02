/* Periodic checkpoint policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef CHECKPOINT_POLICY_H
#define CHECKPOINT_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#include "app/app_types.h"

#define CHECKPOINT_INTERVAL_MS 60000LL

struct checkpoint_policy_state {
    uint32_t last_persisted_steps;
    int64_t last_checkpoint_ms;
};

void checkpoint_policy_init(struct checkpoint_policy_state *state,
                            uint32_t persisted_steps,
                            int64_t now_ms);
bool checkpoint_policy_should_run(const struct checkpoint_policy_state *state,
                                  int64_t now_ms);
bool checkpoint_policy_should_save_steps(const struct checkpoint_policy_state *state,
                                         uint32_t current_steps);
void checkpoint_policy_mark_run(struct checkpoint_policy_state *state,
                                uint32_t current_steps,
                                int64_t now_ms);
void checkpoint_policy_mark_steps_saved(struct checkpoint_policy_state *state,
                                        uint32_t current_steps);
enum time_source checkpoint_policy_restore_source(bool rtc_valid,
                                                  bool checkpoint_available);

#endif
