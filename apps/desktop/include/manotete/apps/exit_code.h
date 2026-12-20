#ifndef MANOTETE_APPS_EXIT_CODE_H
#define MANOTETE_APPS_EXIT_CODE_H

#include <cstdint>

namespace manotete::apps {
/// The codes a launch reports: a launch that never started and one that was
/// interrupted keep their own code, so a supervisor can tell either from a
/// plain success or failure.
enum class exit_code : std::uint8_t {
    Completed = 0,
    Failed = 1,
    Interrupted = 2,
    NotStarted = 3,
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_EXIT_CODE_H
