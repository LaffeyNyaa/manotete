#ifndef MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// How a label is fitted into its box: the available width, the preferred size
/// and the horizontal padding, bundled so the floats cannot trade places.
struct font_fit {
    float width = 0.0F;
    int preferred = 0;
    float padding = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_HOST_FORM_INTERNAL_TYPES_H
