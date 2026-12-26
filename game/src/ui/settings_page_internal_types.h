#ifndef MANOTETE_GAME_UI_SETTINGS_PAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SETTINGS_PAGE_INTERNAL_TYPES_H

#include <string>
#include <vector>

#include "manotete/game/ui/form.h"

namespace manotete::game::ui {
/// Localized dropdown labels. The dropdown panel takes string vectors, so the
/// names are cached and rebuilt only when the language changes; the option
/// sets themselves are fixed.
struct localized_labels {
    std::string language;
    std::vector<std::string> display_modes;
    std::vector<std::string> languages;
};

/// The three rows of the game tab, measured once per frame.
struct game_rows {
    row_boxes nickname;
    row_boxes fps;
    row_boxes language;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SETTINGS_PAGE_INTERNAL_TYPES_H
