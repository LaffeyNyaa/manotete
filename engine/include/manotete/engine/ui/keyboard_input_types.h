#ifndef MANOTETE_ENGINE_UI_KEYBOARD_INPUT_TYPES_H
#define MANOTETE_ENGINE_UI_KEYBOARD_INPUT_TYPES_H

#include <string>
#include <vector>

#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Key presses and committed and provisional text queued for one frame.
struct keyboard_values {
    std::vector<key_event> keys;
    std::string text_input;
    std::string composition;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_KEYBOARD_INPUT_TYPES_H
