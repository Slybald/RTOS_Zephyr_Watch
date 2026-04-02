/* Pure storage policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "storage/storage_policy.h"

struct storage_policy_actions storage_policy_plan(bool storage_ready,
                                                  uint8_t stored_schema_version,
                                                  uint8_t target_schema_version,
                                                  uint32_t migrated_legacy_mask,
                                                  uint32_t corrupt_mask)
{
    struct storage_policy_actions actions = {
        .write_schema_version = stored_schema_version != target_schema_version,
        .rewrite_canonical_mask = migrated_legacy_mask,
        .self_heal_mask = storage_ready ? corrupt_mask : 0U,
    };

    return actions;
}
