/* RTC Time Management — SPDX-License-Identifier: Apache-2.0 */
#ifndef RTC_TIME_H
#define RTC_TIME_H

#include <stdbool.h>
#include <stdint.h>

#include "app/app_types.h"

typedef void (*time_second_tick_handler_t)(void *user_data);

void rtc_time_init(void);
bool time_sync_from_ble_payload(const struct time_sync_payload *payload);
bool time_set_manual_local(const struct civil_datetime *local_dt);
bool time_get_unix(uint32_t *timestamp_out);
void time_get_status(struct time_status_snapshot *out);
bool time_second_tick_is_hardware_backed(void);
int time_second_tick_set_handler(time_second_tick_handler_t handler, void *user_data);
int time_second_tick_set_enabled(bool enabled);

#endif
