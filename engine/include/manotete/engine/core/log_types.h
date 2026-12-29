#ifndef MANO_ENGINE_CORE_LOG_TYPES_H
#define MANO_ENGINE_CORE_LOG_TYPES_H

/// Severity of one engine log record.
typedef enum mano_log_level {
    MANO_LOG_LEVEL_INFO = 0,
    MANO_LOG_LEVEL_WARNING,
    MANO_LOG_LEVEL_ERROR,
} mano_log_level_t;

/// One record's wall-clock time, split into the fields the log head prints.
typedef struct mano_log_calendar {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
    int millisecond;
} mano_log_calendar_t;

#endif // MANO_ENGINE_CORE_LOG_TYPES_H
