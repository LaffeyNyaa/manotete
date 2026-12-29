#include "manotete/engine/platform/keyboard.h"

#include "manotete/engine/platform/keyboard_probe.h"

int mano_keyboard_on_screen_keyboard_height(void) {
    return mano_keyboard_probe_height(mano_keyboard_probe_instance());
}
