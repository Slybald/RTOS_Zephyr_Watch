/* UTC/local time helpers — SPDX-License-Identifier: Apache-2.0 */

#include "time/time_utils.h"

#include <stddef.h>

static bool is_leap_year(int year)
{
    if ((year % 4) != 0) {
        return false;
    }

    if ((year % 100) != 0) {
        return true;
    }

    return (year % 400) == 0;
}

int time_utils_days_in_month(int year, int month)
{
    static const uint8_t month_lengths[] = {
        31U, 28U, 31U, 30U, 31U, 30U,
        31U, 31U, 30U, 31U, 30U, 31U,
    };

    if (month < 1 || month > 12) {
        return 0;
    }

    if (month == 2 && is_leap_year(year)) {
        return 29;
    }

    return month_lengths[month - 1];
}

static int64_t floor_div(int64_t num, int64_t den)
{
    int64_t q = num / den;
    int64_t r = num % den;

    if ((r != 0) && ((r < 0) != (den < 0))) {
        q--;
    }

    return q;
}

static int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= (month <= 2U);
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = (unsigned)(year - era * 400);
    const unsigned doy = (153U * (month + (month > 2U ? (unsigned)-3 : 9U)) + 2U) / 5U
                       + day - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;

    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int *year, unsigned *month, unsigned *day)
{
    z += 719468;
    const int era = (int)(z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - (int64_t)era * 146097);
    const unsigned yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    const int y = (int)yoe + era * 400;
    const unsigned doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    const unsigned mp = (5U * doy + 2U) / 153U;

    *day = doy - (153U * mp + 2U) / 5U + 1U;
    *month = mp + (mp < 10U ? 3U : (unsigned)-9);
    *year = y + (*month <= 2U);
}

bool time_utils_unix_to_utc_datetime(int64_t unix_utc_s,
                                     struct civil_datetime *out)
{
    int64_t days;
    int64_t seconds_of_day;
    unsigned month;
    unsigned day;

    if (out == NULL) {
        return false;
    }

    days = floor_div(unix_utc_s, 86400);
    seconds_of_day = unix_utc_s - (days * 86400);

    if (seconds_of_day < 0) {
        seconds_of_day += 86400;
        days--;
    }

    civil_from_days(days, &out->year, &month, &day);

    out->month = (int)month;
    out->day = (int)day;
    out->hour = (int)(seconds_of_day / 3600);
    out->minute = (int)((seconds_of_day % 3600) / 60);
    out->second = (int)(seconds_of_day % 60);

    return true;
}

bool time_utils_datetime_to_unix_utc(const struct civil_datetime *dt,
                                     int64_t *unix_utc_s)
{
    int max_day;

    if (dt == NULL || unix_utc_s == NULL) {
        return false;
    }

    max_day = time_utils_days_in_month(dt->year, dt->month);
    if (max_day == 0 ||
        dt->day < 1 || dt->day > max_day ||
        dt->hour < 0 || dt->hour > 23 ||
        dt->minute < 0 || dt->minute > 59 ||
        dt->second < 0 || dt->second > 59) {
        return false;
    }

    int64_t days = days_from_civil(dt->year, (unsigned)dt->month, (unsigned)dt->day);
    *unix_utc_s = days * 86400
                + (int64_t)dt->hour * 3600
                + (int64_t)dt->minute * 60
                + dt->second;

    return true;
}

bool time_utils_local_datetime_to_unix_utc(const struct civil_datetime *local_dt,
                                           int16_t utc_offset_min,
                                           int64_t *unix_utc_s)
{
    int64_t local_unix;

    if (local_dt == NULL || unix_utc_s == NULL) {
        return false;
    }

    if (!time_utils_datetime_to_unix_utc(local_dt, &local_unix)) {
        return false;
    }

    *unix_utc_s = local_unix - ((int64_t)utc_offset_min * 60);
    return true;
}

bool time_utils_unix_to_local_datetime(uint32_t unix_utc_s, int16_t utc_offset_min,
                                       struct civil_datetime *out)
{
    int64_t local_unix = (int64_t)unix_utc_s + ((int64_t)utc_offset_min * 60);
    return time_utils_unix_to_utc_datetime(local_unix, out);
}

void time_utils_clamp_day_of_month(struct civil_datetime *dt)
{
    int max_day;

    if (dt == NULL) {
        return;
    }

    max_day = time_utils_days_in_month(dt->year, dt->month);
    if (max_day <= 0) {
        return;
    }

    if (dt->day < 1) {
        dt->day = 1;
    } else if (dt->day > max_day) {
        dt->day = max_day;
    }
}

uint32_t time_utils_local_day_key(uint32_t unix_utc_s, int16_t utc_offset_min)
{
    struct civil_datetime dt;

    if (!time_utils_unix_to_local_datetime(unix_utc_s, utc_offset_min, &dt)) {
        return 0U;
    }

    return (uint32_t)(dt.year * 10000 + dt.month * 100 + dt.day);
}
