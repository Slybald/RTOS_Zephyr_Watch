/* NVS Settings Persistence — SPDX-License-Identifier: Apache-2.0 */
#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "app/app_types.h"

#define STORAGE_SCHEMA_VERSION 2U

void storage_init(void);

bool storage_is_ok(void);
void storage_get_status_snapshot(struct storage_status_snapshot *out);

void storage_save_schema_version(uint8_t version);
uint8_t storage_load_schema_version(void);

void storage_save_theme(uint8_t theme_idx);
uint8_t storage_load_theme(void);

void storage_save_steps(uint32_t steps);
uint32_t storage_load_steps(void);

void storage_save_last_sync(uint32_t timestamp);
uint32_t storage_load_last_sync(void);

void storage_save_last_known_unix(uint32_t timestamp);
uint32_t storage_load_last_known_unix(void);

void storage_save_utc_offset_min(int16_t utc_offset_min);
int16_t storage_load_utc_offset_min(void);

void storage_save_last_local_day(uint32_t day_key);
uint32_t storage_load_last_local_day(void);

#endif
