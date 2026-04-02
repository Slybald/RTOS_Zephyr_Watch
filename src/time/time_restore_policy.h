/* Pure time restore policy helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef TIME_RESTORE_POLICY_H
#define TIME_RESTORE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#include "app/app_types.h"

struct time_restore_policy_decision {
    bool synced;
    bool has_timestamp;
    uint32_t timestamp;
    enum time_source source;
};

struct time_restore_policy_decision time_restore_policy_select(bool rtc_valid,
                                                               uint32_t rtc_timestamp,
                                                               uint32_t checkpoint_timestamp);
int16_t time_restore_policy_normalize_utc_offset(int16_t utc_offset_min);
bool time_restore_policy_validate_manual_local(const struct civil_datetime *local_dt);

#endif
