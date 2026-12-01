#pragma once

namespace mano::engine::platform {

/** Height of the on-screen keyboard in window pixels, zero when it is hidden.
    Android reports it only through window insets, which no other supported
    platform exposes, so callers that lift content above the keyboard treat
    zero as "no keyboard". */
int on_screen_keyboard_height();

} // namespace mano::engine::platform
