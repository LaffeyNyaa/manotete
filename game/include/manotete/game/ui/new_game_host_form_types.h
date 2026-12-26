#ifndef MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H

#include <string_view>

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The three texts of one voice row, kept together so a call site cannot mix a
/// row's label with its button captions.
struct voice_row_texts {
    std::string_view label;
    std::string_view online;
    std::string_view config;
};

/// The widget ids of one voice row, bundled for the same reason as its texts.
struct voice_row_widgets {
    engine::ui::widget_id main_id;
    engine::ui::widget_id online_id;
    engine::ui::widget_id config_id;
};

/// The checkbox states of one voice row; bundled because five adjacent bools
/// would pass silently in the wrong order.
struct voice_row_flags {
    bool checked = false;
    bool online_checked = false;
    bool online_enabled = false;
    bool config_enabled = false;
    bool primary_enabled = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H
