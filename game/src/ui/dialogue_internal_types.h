#ifndef MANOTETE_GAME_UI_DIALOGUE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_DIALOGUE_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// The fade and caption band of the scrolling body, bundled so the two
/// adjacent floats cannot trade places at a call site.
struct text_body_layout {
    float opacity;
    float name_height;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOGUE_INTERNAL_TYPES_H
