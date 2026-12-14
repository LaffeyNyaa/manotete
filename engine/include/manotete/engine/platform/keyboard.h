#ifndef MANOTETE_ENGINE_PLATFORM_KEYBOARD_H
#define MANOTETE_ENGINE_PLATFORM_KEYBOARD_H

namespace manotete::engine::platform {
/** Height of the on-screen keyboard in window pixels, zero when it is hidden.
    Android reports it only through window insets, which no other supported
    platform exposes, so callers that lift content above the keyboard treat
    zero as "no keyboard". */
int on_screen_keyboard_height();
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_KEYBOARD_H
