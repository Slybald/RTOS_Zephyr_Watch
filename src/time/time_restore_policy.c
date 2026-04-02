/* Pure time restore policy helpers — SPDX-License-Identifier: Apache-2.0 */

#include "time/time_restore_policy.h"

#include <stddef.h>

#include "control/checkpoint_policy.h"

struct time_restore_policy_decision time_restore_policy_select(bool rtc_valid,
                                                               uint32_t rtc_timestamp,
                                                               uint32_t checkpoint_timestamp)
{
    struct time_restore_policy_decision decision = {
        .synced = false,
        .has_timestamp = false,
        .timestamp = 0U,
        .source = TIME_SOURCE_NONE,
    };

    decision.source =
        checkpoint_policy_restore_source(rtc_valid, checkpoint_timestamp != 0U);

    switch (decision.source) {
    case TIME_SOURCE_RTC:
        decision.synced = true;
        decision.has_timestamp = true;
        decision.timestamp = rtc_timestamp;
        break;
    case TIME_SOURCE_CHECKPOINT:
        decision.synced = true;
        decision.has_timestamp = true;
        decision.timestamp = checkpoint_timestamp;
        break;
    case TIME_SOURCE_NONE:
    case TIME_SOURCE_BLE:
    case TIME_SOURCE_MANUAL:
    default:
        break;
    }

    return decision;
}

int16_t time_restore_policy_normalize_utc_offset(int16_t utc_offset_min)
{
    if (utc_offset_min < TIME_SYNC_UTC_OFFSET_MIN ||
        utc_offset_min > TIME_SYNC_UTC_OFFSET_MAX) {
        return 0;
    }

    return utc_offset_min;
}

bool time_restore_policy_validate_manual_local(const struct civil_datetime *local_dt)
{
    if (local_dt == NULL) {
        return false;
    }

    return local_dt->year >= 2024 && local_dt->year <= 2099;
}
