#ifndef MANOTETE_GAME_UI_PLAY_NOTICES_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_NOTICES_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// A notice's box, measured before any of them is placed: the stack can only be
/// trimmed against heights that are already known.
struct notice_measure {
    float inner_width = 0.0F;
    float text_height = 0.0F;
    float box_width = 0.0F;
    float box_height = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_NOTICES_INTERNAL_TYPES_H
