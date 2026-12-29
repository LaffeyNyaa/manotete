#ifndef MANO_ENGINE_PLATFORM_KEYBOARD_H
#define MANO_ENGINE_PLATFORM_KEYBOARD_H

/// Reads the height of the on-screen keyboard in window pixels, zero when it is
/// hidden. Android reports it only through window insets, which no other
/// supported platform exposes, so callers that lift content above the keyboard
/// treat zero as "no keyboard".
/// @return The cached height of the on-screen keyboard, zero wherever the
/// platform never reports one.
int mano_keyboard_on_screen_keyboard_height(void);

#endif // MANO_ENGINE_PLATFORM_KEYBOARD_H
