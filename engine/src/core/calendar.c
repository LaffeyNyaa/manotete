#include "manotete/engine/core/calendar.h"

#include <stdint.h>

#include <SDL3/SDL.h>

static const int64_t SECONDS_PER_DAY = 86400;

static const int64_t NANOSECONDS_PER_SECOND = 1000000000;

// Floor division keeps pre-epoch instants on the day that contains them
// instead of truncating toward zero.
static int64_t floor_div(int64_t value, int64_t divisor) {
    int64_t quotient = value / divisor;

    if (value % divisor < 0) {
        --quotient;
    }

    return quotient;
}

static int64_t floor_mod(int64_t value, int64_t divisor) {
    const int64_t remainder = value % divisor;
    return remainder < 0 ? remainder + divisor : remainder;
}

// Howard Hinnant's civil-from-days algorithm maps a day count since 1970-01-01
// to the proleptic Gregorian date without relying on the C library's limited
// time_t range.
static void civil_from_days(int64_t days, int *year, int *month, int *day) {
    const int64_t shifted = days + 719468;
    const int64_t era = floor_div(shifted, 146097);
    const int64_t day_of_era = shifted - era * 146097;

    const int64_t year_of_era = (day_of_era - day_of_era / 1460 +
                                 day_of_era / 36524 - day_of_era / 146096) /
                                365;

    const int64_t year_value = year_of_era + era * 400;

    const int64_t day_of_year =
        day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);

    const int64_t month_prime = (5 * day_of_year + 2) / 153;
    const int64_t day_value = day_of_year - (153 * month_prime + 2) / 5 + 1;

    const int64_t month_value =
        month_prime < 10 ? month_prime + 3 : month_prime - 9;

    *year = (int)(year_value + (month_value <= 2 ? 1 : 0));
    *month = (int)month_value;
    *day = (int)day_value;
}

mano_calendar_t mano_calendar_from_epoch_utc(int64_t epoch_seconds) {
    const int64_t days = floor_div(epoch_seconds, SECONDS_PER_DAY);
    const int64_t second_of_day = floor_mod(epoch_seconds, SECONDS_PER_DAY);
    mano_calendar_t calendar;

    civil_from_days(days, &calendar.year, &calendar.month, &calendar.day);
    calendar.hour = (int)(second_of_day / 3600);
    calendar.minute = (int)((second_of_day % 3600) / 60);
    calendar.second = (int)(second_of_day % 60);
    return calendar;
}

mano_calendar_t mano_calendar_from_epoch_local(int64_t epoch_seconds) {
    const int64_t maximum = INT64_MAX / NANOSECONDS_PER_SECOND;
    const int64_t minimum = INT64_MIN / NANOSECONDS_PER_SECOND;

    if (epoch_seconds > maximum || epoch_seconds < minimum) {
        return mano_calendar_from_epoch_utc(epoch_seconds);
    }

    SDL_DateTime broken;

    // SDL resolves the platform time zone (including daylight saving) without
    // the shared `struct tm` nor any POSIX-specific conversion.
    if (!SDL_TimeToDateTime(epoch_seconds * NANOSECONDS_PER_SECOND, &broken,
                            true)) {
        return mano_calendar_from_epoch_utc(epoch_seconds);
    }

    const mano_calendar_t calendar = {
        broken.year, broken.month,  broken.day,
        broken.hour, broken.minute, broken.second,
    };

    return calendar;
}
