#ifndef MANOTETE_ENGINE_CORE_LOG_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_CORE_LOG_INTERNAL_TYPES_H

namespace manotete::engine::core {
/// One record's wall-clock time, split into the fields the log head prints.
struct calendar {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int millisecond = 0;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_LOG_INTERNAL_TYPES_H
