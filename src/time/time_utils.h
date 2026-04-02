/* UTC/local time helpers — SPDX-License-Identifier: Apache-2.0 */
#ifndef TIME_UTILS_H
#define TIME_UTILS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "app/app_types.h"

bool time_utils_unix_to_utc_datetime(int64_t unix_utc_s,
                                     struct civil_datetime *out);
bool time_utils_datetime_to_unix_utc(const struct civil_datetime *dt,
                                     int64_t *unix_utc_s);
bool time_utils_local_datetime_to_unix_utc(const struct civil_datetime *local_dt,
                                           int16_t utc_offset_min,
                                           int64_t *unix_utc_s);
bool time_utils_unix_to_local_datetime(uint32_t unix_utc_s, int16_t utc_offset_min,
                                       struct civil_datetime *out);
int time_utils_days_in_month(int year, int month);
void time_utils_clamp_day_of_month(struct civil_datetime *dt);
uint32_t time_utils_local_day_key(uint32_t unix_utc_s, int16_t utc_offset_min);

#endif
