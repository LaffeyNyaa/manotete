#include "mano/apps/startup.h"

#include <string>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#ifdef __ANDROID__
#include "mano/apps/android_assets.h"
#endif

#ifdef _WIN32
#include "mano/apps/console_attach.h"
#endif

namespace mano::apps {

void begin_startup() {
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");

    /* The SDL activity overrides the manifest orientation whenever a window is
       created, so the landscape hint has to be set here. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    extract_android_assets(MANO_PROJECT_VERSION);
#endif

    mano::engine::i18n::set_language(mano::engine::i18n::detect());

    const std::string language_code(mano::engine::i18n::language());

    mano::engine::core::log_info(mano::engine::i18n::key::logStartup,
                                 MANO_PROJECT_VERSION, SDL_GetPlatform(),
                                 language_code.c_str());
}

int finish_process(int code) {
    mano::engine::core::log_info(mano::engine::i18n::key::logShutdown);
    mano::engine::core::log_close();

#ifdef _WIN32
    console::finish_shutdown();
#endif

    return code;
}

} // namespace mano::apps
