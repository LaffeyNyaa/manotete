#include <cstdint>
#include <exception>
#include <optional>
#include <span>

#include <SDL3/SDL.h>

#if defined(__ANDROID__) || defined(_WIN32)
#include <SDL3/SDL_main.h>
#endif

#include "manotete/apps/command_line.h"
#include "manotete/apps/headless.h"
#include "manotete/apps/startup.h"
#include "manotete/apps/windowed.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

#ifdef _WIN32
#include "manotete/apps/console_attach.h"
#endif

namespace {
/** The codes a launch reports: a launch that never started and one that was
    interrupted keep their own code, so a supervisor can tell either from a
    plain success or failure. */
enum class exit_code : std::uint8_t {
    Completed = 0,
    Failed = 1,
    Interrupted = 2,
    NotStarted = 3,
};
} // namespace

int main(int argc, char *argv[]) {
#ifdef _WIN32
    manotete::apps::console::attach();
#endif

    manotete::apps::begin_startup();

    int result = static_cast<int>(exit_code::NotStarted);

    try {
        const std::optional<manotete::apps::command_line> options =
            manotete::apps::parse_command_line(std::span(argv, argc));

        if (options) {
            result = options->mode == manotete::apps::launch_mode::Windowed
                         ? manotete::apps::run_windowed(*options)
                         : manotete::apps::run_headless(*options);
        }
    } catch (const std::exception &error) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logUnexpectedError, error.what());

        result = static_cast<int>(exit_code::Failed);
    } catch (...) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logUnexpectedErrorUnknown);

        result = static_cast<int>(exit_code::Failed);
    }

    return manotete::apps::finish_process(result);
}
