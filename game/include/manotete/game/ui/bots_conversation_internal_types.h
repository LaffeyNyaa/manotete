#ifndef MANOTETE_GAME_UI_BOTS_CONVERSATION_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_BOTS_CONVERSATION_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// Text styles of the conversation pane, built once per frame so the layout
/// pass and the draw pass always measure with the same faces.
struct bot_row_styles {
    engine::ui::text_style reply;
    engine::ui::text_style heard;
    engine::ui::text_style notice;
    engine::ui::text_style name;
    engine::ui::text_style system;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_BOTS_CONVERSATION_INTERNAL_TYPES_H
