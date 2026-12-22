#include "manotete/apps/startup.h"

#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/apps/console_attach.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/pref_migration.h"

#ifdef __ANDROID__
#include "manotete/apps/android_assets.h"
#endif

#ifndef _WIN32
namespace manotete::apps::console {
bool interrupted() { return false; }

void finish_shutdown() {}
} // namespace manotete::apps::console
#endif

namespace manotete::apps {
void begin_startup() {
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");

    // The SDL activity overrides the manifest orientation whenever a window is
    // created, so the landscape hint has to be set here.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    extract_android_assets(MANOTETE_PROJECT_VERSION);
#endif

    manotete::engine::i18n::set_language(manotete::engine::i18n::detect());

    // The migration must finish before the first log record opens the log
    // file in `<base>/logs`: a later move of the nested `logs` folder would
    // then conflict with the open file inside and never complete on Windows.
    manotete::engine::platform::pref_migration_run();

    const std::string_view language_code = manotete::engine::i18n::language();
    const std::string_view platform{SDL_GetPlatform()};

    manotete::engine::core::log_info(manotete::engine::i18n::key::logStartup,
                                     MANOTETE_PROJECT_VERSION, platform,
                                     language_code);
}

int finish_process(int code) {
    manotete::engine::core::log_info(manotete::engine::i18n::key::logShutdown);
    manotete::engine::core::log_close();

    console::finish_shutdown();

    return code;
}
} // namespace manotete::apps
