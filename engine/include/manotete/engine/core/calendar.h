#ifndef MANO_ENGINE_CORE_CALENDAR_H
#define MANO_ENGINE_CORE_CALENDAR_H

#include <stdint.h>

/// One instant split into Gregorian calendar fields.
typedef struct mano_calendar {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
} mano_calendar_t;

/// @return `epoch_seconds` (seconds since the Unix epoch) in UTC.
mano_calendar_t mano_calendar_from_epoch_utc(int64_t epoch_seconds);

/// @return `epoch_seconds` (seconds since the Unix epoch) in the local time
/// zone, falling back to UTC when the platform cannot resolve it. Safe to call
/// from any thread.
mano_calendar_t mano_calendar_from_epoch_local(int64_t epoch_seconds);

#endif // MANO_ENGINE_CORE_CALENDAR_H
