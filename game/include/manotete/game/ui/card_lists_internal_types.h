#ifndef MANOTETE_GAME_UI_CARD_LISTS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CARD_LISTS_INTERNAL_TYPES_H

#include <cstddef>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/ui/cards_types.h"

namespace manotete::game::ui {
/// One card list's labels, widget ids and callbacks, so the character and map
/// pages share one draw path.
struct card_list_spec {
    core::screen screen = core::screen::CharacterList;
    std::string_view title;
    std::string_view plus_label;
    core::dialog_kind import_kind = core::dialog_kind::None;
    std::string_view import_filter;
    std::string_view import_extension;
    engine::ui::widget_id import_id = 0;
    std::string_view card_family;
    engine::ui::widget_id scroll_id = 0;
    card_grid_style style;
    core::delete_kind delete_kind = core::delete_kind::None;
    void (*collect)(core::game &, std::vector<card_view> &) = nullptr;
    std::size_t (*create)(core::game &) = nullptr;
    void (*open_edit)(core::game &, std::size_t) = nullptr;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARD_LISTS_INTERNAL_TYPES_H
