#include <exception>
#include <optional>

#include <SDL3/SDL.h>

#if defined(__ANDROID__) || defined(_WIN32)
#include <SDL3/SDL_main.h>
#endif

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/apps/command_line.h"
#include "mano/apps/headless.h"
#include "mano/apps/startup.h"
#include "mano/apps/windowed.h"

#ifdef _WIN32
#include "mano/apps/console_attach.h"
#endif

int main(int argc, char *argv[]) {
#ifdef _WIN32
    mano::apps::console::attach();
#endif

    mano::apps::begin_startup();

    int result = 1;

    try {
        const std::optional<mano::apps::command_line> options =
            mano::apps::parse_command_line(argc, argv);

        if (options) {
            result = options->mode == mano::apps::launch_mode::Windowed
                         ? mano::apps::run_windowed(*options)
                         : mano::apps::run_headless(*options);
        }
    } catch (const std::exception &error) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logUnexpectedError, error.what());
    } catch (...) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logUnexpectedErrorUnknown);
    }

    return mano::apps::finish_process(result);
}
