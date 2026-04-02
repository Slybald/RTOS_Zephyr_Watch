/* Pure storage policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef STORAGE_POLICY_H
#define STORAGE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

struct storage_policy_actions {
    bool write_schema_version;
    uint32_t rewrite_canonical_mask;
    uint32_t self_heal_mask;
};

struct storage_policy_actions storage_policy_plan(bool storage_ready,
                                                  uint8_t stored_schema_version,
                                                  uint8_t target_schema_version,
                                                  uint32_t migrated_legacy_mask,
                                                  uint32_t corrupt_mask);

#endif
