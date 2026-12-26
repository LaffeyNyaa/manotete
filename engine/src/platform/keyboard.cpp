#include "manotete/engine/platform/keyboard.h"

#include <SDL3/SDL.h>

#include "manotete/engine/platform/keyboard_probe.h"

namespace manotete::engine::platform {
int keyboard::on_screen_keyboard_height() {
#ifdef SDL_PLATFORM_ANDROID
    return detail::keyboard_probe::instance().height();
#else
    return 0;
#endif
}
} // namespace manotete::engine::platform
