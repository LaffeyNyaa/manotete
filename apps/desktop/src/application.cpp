#include "manotete/apps/application.h"

#include <exception>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/apps/command_line.h"
#include "manotete/apps/command_line_parser.h"
#include "manotete/apps/console_host.h"
#include "manotete/apps/exit_code.h"
#include "manotete/apps/launcher.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/pref_migration.h"

#ifdef __ANDROID__
#include "manotete/apps/android_asset_extractor.h"
#endif

namespace manotete::apps {
struct application::impl {
    console_host console;
    command_line_parser parser;
    launcher run_modes;

    impl() : run_modes(console) {}

    /// Applies the platform setup, the selected language and the startup log
    /// record every launch needs, before SDL creates a window or an event
    /// queue.
    /// @throws std::exception when asset extraction, preference migration or
    ///         the startup log record fails.
    static void begin_startup() {
#ifdef __ANDROID__
        SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");

        // The SDL activity overrides the manifest orientation whenever a window
        // is created, so the landscape hint has to be set here.
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

        android_asset_extractor extractor;
        extractor.extract(MANOTETE_PROJECT_VERSION);
#endif

        manotete::engine::i18n::locale::set_language(
            manotete::engine::i18n::locale::detect());

        // The migration must finish before the first log record opens the log
        // file in `<base>/logs`: a later move of the nested `logs` folder would
        // then conflict with the open file inside and never complete on
        // Windows.
        manotete::engine::platform::pref_migration::pref_migration_run();

        const std::string_view language_code =
            manotete::engine::i18n::locale::language();

        const std::string_view platform{SDL_GetPlatform()};

        manotete::engine::core::log_info(
            manotete::engine::i18n::key::logStartup, MANOTETE_PROJECT_VERSION,
            platform, language_code);
    }

    /// Ends the process the same way however it ran: the shutdown record, the
    /// log file, then a terminal that is closing.
    /// @param code Exit code computed by the run.
    /// @return `code`.
    /// @throws std::exception when logging the shutdown record fails.
    [[nodiscard]] int finish_process(int code) const {
        manotete::engine::core::log_info(
            manotete::engine::i18n::key::logShutdown);

        manotete::engine::core::log::close();

        console.finish_shutdown();

        return code;
    }

    /// @param argv Argument vector including the program name.
    /// @return One of `exit_code`; launch exceptions are logged and converted.
    /// @throws std::bad_alloc when logging allocates.
    int run(std::span<char *> argv) {
        console.attach();
        begin_startup();

        int result = static_cast<int>(exit_code::NotStarted);

        try {
            const std::optional<command_line> options = parser.parse(argv);

            if (options) {
                result = options->mode == launch_mode::Windowed
                             ? run_modes.run_windowed(*options)
                             : run_modes.run_headless(*options);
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

        return finish_process(result);
    }
};

application::application() : impl_(std::make_unique<impl>()) {}

application::~application() = default;

int application::run(std::span<char *> argv) { return impl_->run(argv); }
} // namespace manotete::apps
