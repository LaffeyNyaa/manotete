#include "manotete/apps/headless.h"

#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/apps/console_attach.h"
#include "manotete/apps/exit_code.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/headless.h"

namespace manotete::apps {
namespace {
/// A room tick every 10 ms keeps the server responsive without spinning.
constexpr std::uint64_t headless_tick_ms = 10;

int run_import(const std::string &package) {
    return manotete::game::core::headless_import(package)
               ? static_cast<int>(exit_code::Completed)
               : static_cast<int>(exit_code::Failed);
}

int run_map(std::string_view map_query) {
    manotete::game::core::headless_server server;

    if (!server.open(map_query)) {
        return static_cast<int>(exit_code::Failed);
    }

    for (;;) {
        // A control event from before SDL's event queue existed never reached
        // it, so it is honoured here as well.
        if (console::interrupted()) {
            return static_cast<int>(exit_code::Interrupted);
        }

        if (!server.tick()) {
            break;
        }

        SDL_Delay(headless_tick_ms);
    }

    return server.failed() ? static_cast<int>(exit_code::Failed)
                           : static_cast<int>(exit_code::Completed);
}
} // namespace

int run_headless(const command_line &args) {
    if (!SDL_Init(SDL_INIT_EVENTS)) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliSdlInitFailed, SDL_GetError());

        SDL_Quit();
        return static_cast<int>(exit_code::Failed);
    }

    const int result = args.mode == launch_mode::Import
                           ? run_import(args.argument)
                           : run_map(args.argument);

    SDL_Quit();
    return result;
}
} // namespace manotete::apps
