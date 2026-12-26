#ifndef MANOTETE_GAME_UI_SCENE_EDIT_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCENE_EDIT_INTERNAL_TYPES_H

#include <array>
#include <string_view>

#include "manotete/engine/ui/widget_common.h"

namespace manotete::game::ui {
using engine::ui::widget_id;

/// One position axis row: the label, its buffer and the key it commits under.
struct axis_field {
    std::string_view label;
    widget_id id = 0;
    float top = 0.0F;
    std::array<char, 32> *buffer = nullptr;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_EDIT_INTERNAL_TYPES_H
