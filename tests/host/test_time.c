#include <assert.h>
#include <stdint.h>

#include "time/step_persist.h"
#include "time/time_restore_policy.h"
#include "time/time_utils.h"
#include "test_suite.h"

static void test_time_roundtrip(void)
{
    struct civil_datetime dt = {
        .year = 2026,
        .month = 3,
        .day = 8,
        .hour = 19,
        .minute = 45,
        .second = 30,
    };
    struct civil_datetime roundtrip;
    int64_t unix_utc;

    assert(time_utils_datetime_to_unix_utc(&dt, &unix_utc));
    assert(time_utils_unix_to_utc_datetime(unix_utc, &roundtrip));
    assert(roundtrip.year == dt.year);
    assert(roundtrip.month == dt.month);
    assert(roundtrip.day == dt.day);
    assert(roundtrip.hour == dt.hour);
    assert(roundtrip.minute == dt.minute);
    assert(roundtrip.second == dt.second);
}

static void test_local_day_key(void)
{
    uint32_t utc = 1772999130U;
    uint32_t day_key = time_utils_local_day_key(utc, 60);
    struct civil_datetime local_dt;

    assert(time_utils_unix_to_local_datetime(utc, 60, &local_dt));
    assert(local_dt.hour == 20);
    assert(day_key == 20260308U);
}

static void test_local_day_key_rollover(void)
{
    uint32_t utc = 1772843400U; /* 2026-03-07 00:30:00 UTC */
    struct civil_datetime local_dt;

    assert(time_utils_unix_to_local_datetime(utc, -120, &local_dt));
    assert(local_dt.year == 2026);
    assert(local_dt.month == 3);
    assert(local_dt.day == 6);
    assert(local_dt.hour == 22);
    assert(local_dt.minute == 30);
    assert(time_utils_local_day_key(utc, -120) == 20260306U);
}

static void test_local_day_key_positive_rollover(void)
{
    struct civil_datetime utc_dt = {
        .year = 2026,
        .month = 3,
        .day = 8,
        .hour = 23,
        .minute = 30,
        .second = 0,
    };
    int64_t unix_utc;

    assert(time_utils_datetime_to_unix_utc(&utc_dt, &unix_utc));
    assert(time_utils_local_day_key((uint32_t)unix_utc, 120) == 20260309U);
}

static void test_time_invalid_dates(void)
{
    int64_t unix_utc;
    struct civil_datetime valid_leap = {
        .year = 2024,
        .month = 2,
        .day = 29,
        .hour = 12,
        .minute = 0,
        .second = 0,
    };
    struct civil_datetime invalid_feb_31 = {
        .year = 2026,
        .month = 2,
        .day = 31,
        .hour = 12,
        .minute = 0,
        .second = 0,
    };
    struct civil_datetime invalid_feb_29 = {
        .year = 2025,
        .month = 2,
        .day = 29,
        .hour = 12,
        .minute = 0,
        .second = 0,
    };
    struct civil_datetime invalid_april_31 = {
        .year = 2026,
        .month = 4,
        .day = 31,
        .hour = 12,
        .minute = 0,
        .second = 0,
    };

    assert(time_utils_datetime_to_unix_utc(&valid_leap, &unix_utc));
    assert(!time_utils_datetime_to_unix_utc(&invalid_feb_31, &unix_utc));
    assert(!time_utils_datetime_to_unix_utc(&invalid_feb_29, &unix_utc));
    assert(!time_utils_datetime_to_unix_utc(&invalid_april_31, &unix_utc));
}

static void test_local_datetime_to_unix_utc(void)
{
    struct civil_datetime local_dt = {
        .year = 2026,
        .month = 4,
        .day = 1,
        .hour = 14,
        .minute = 33,
        .second = 0,
    };
    struct civil_datetime utc_dt;
    int64_t unix_utc = 0;

    assert(time_utils_local_datetime_to_unix_utc(&local_dt, 120, &unix_utc));
    assert(time_utils_unix_to_utc_datetime(unix_utc, &utc_dt));
    assert(utc_dt.year == 2026);
    assert(utc_dt.month == 4);
    assert(utc_dt.day == 1);
    assert(utc_dt.hour == 12);
    assert(utc_dt.minute == 33);
    assert(utc_dt.second == 0);
}

static void test_time_clamp_day_of_month(void)
{
    struct civil_datetime leap_feb = {
        .year = 2024,
        .month = 2,
        .day = 31,
        .hour = 10,
        .minute = 0,
        .second = 0,
    };
    struct civil_datetime non_leap_feb = {
        .year = 2025,
        .month = 2,
        .day = 31,
        .hour = 10,
        .minute = 0,
        .second = 0,
    };
    struct civil_datetime april = {
        .year = 2026,
        .month = 4,
        .day = 31,
        .hour = 10,
        .minute = 0,
        .second = 0,
    };

    time_utils_clamp_day_of_month(&leap_feb);
    time_utils_clamp_day_of_month(&non_leap_feb);
    time_utils_clamp_day_of_month(&april);

    assert(leap_feb.day == 29);
    assert(non_leap_feb.day == 28);
    assert(april.day == 30);
    assert(time_utils_days_in_month(2024, 2) == 29);
    assert(time_utils_days_in_month(2025, 2) == 28);
}

static void test_time_restore_policy_priority(void)
{
    struct time_restore_policy_decision decision =
        time_restore_policy_select(true, 1775046814U, 1775046000U);

    assert(decision.synced);
    assert(decision.has_timestamp);
    assert(decision.source == TIME_SOURCE_RTC);
    assert(decision.timestamp == 1775046814U);

    decision = time_restore_policy_select(false, 0U, 1775046000U);
    assert(decision.synced);
    assert(decision.has_timestamp);
    assert(decision.source == TIME_SOURCE_CHECKPOINT);
    assert(decision.timestamp == 1775046000U);

    decision = time_restore_policy_select(false, 0U, 0U);
    assert(!decision.synced);
    assert(!decision.has_timestamp);
    assert(decision.source == TIME_SOURCE_NONE);
}

static void test_time_restore_policy_manual_validation(void)
{
    struct civil_datetime valid = {
        .year = 2026,
        .month = 4,
        .day = 1,
        .hour = 14,
        .minute = 33,
        .second = 45,
    };
    struct civil_datetime too_early = valid;
    struct civil_datetime too_late = valid;

    too_early.year = 2023;
    too_late.year = 2100;

    assert(time_restore_policy_validate_manual_local(&valid));
    assert(!time_restore_policy_validate_manual_local(&too_early));
    assert(!time_restore_policy_validate_manual_local(&too_late));
    assert(!time_restore_policy_validate_manual_local(NULL));

    assert(time_restore_policy_normalize_utc_offset(120) == 120);
    assert(time_restore_policy_normalize_utc_offset(TIME_SYNC_UTC_OFFSET_MAX + 1) == 0);
    assert(time_restore_policy_normalize_utc_offset(TIME_SYNC_UTC_OFFSET_MIN - 1) == 0);
}

static void test_step_persist_policy(void)
{
    struct step_persist_state state;

    step_persist_init(&state, 10U, 1000);
    assert(!step_persist_should_save_on_count(&state, 34U));
    assert(step_persist_should_save_on_count(&state, 35U));
    assert(!step_persist_should_save_on_time(&state, 10U, 2000));
    assert(step_persist_should_save_on_time(&state, 12U, 62000));

    step_persist_mark_saved(&state, 35U, 62000);
    assert(!step_persist_should_save_on_count(&state, 40U));
}

static void test_step_persist_day_rollover(void)
{
    struct step_persist_state state;

    step_persist_init(&state, 120U, 5000);
    assert(!step_persist_should_reset_day(&state, 20260308U));

    step_persist_mark_day(&state, 20260308U);
    assert(!step_persist_should_reset_day(&state, 20260308U));
    assert(step_persist_should_reset_day(&state, 20260309U));

    step_persist_mark_day(&state, 20260309U);
    assert(!step_persist_should_reset_day(&state, 20260309U));
}

void test_time_suite(void)
{
    test_time_roundtrip();
    test_local_day_key();
    test_local_day_key_rollover();
    test_local_day_key_positive_rollover();
    test_time_invalid_dates();
    test_local_datetime_to_unix_utc();
    test_time_clamp_day_of_month();
    test_time_restore_policy_priority();
    test_time_restore_policy_manual_validation();
    test_step_persist_policy();
    test_step_persist_day_rollover();
}
