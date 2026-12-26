#ifndef MANOTETE_GAME_UI_CARDS_DIALOG_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CARDS_DIALOG_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::ui {
/// The separate text and control fades of the dialog body, bundled so the two
/// adjacent floats cannot trade places at a call site.
struct body_fade {
    float text_alpha;
    float control_opacity;
};

/// The dialog's three texts; bundled because swapping two of them at a call
/// site still compiles and silently shows the wrong word.
struct dialog_copy {
    std::string_view title;
    std::string_view text;
    std::string_view confirm;

    /// Whether the confirm button is a destructive action; only the delete
    /// confirmation sets it.
    bool danger = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARDS_DIALOG_INTERNAL_TYPES_H
