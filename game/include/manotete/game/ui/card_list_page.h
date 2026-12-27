#ifndef MANOTETE_GAME_UI_CARD_LIST_PAGE_H
#define MANOTETE_GAME_UI_CARD_LIST_PAGE_H

#include <cstddef>
#include <string_view>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/screen_types.h"
#include "manotete/game/ui/state_edit.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// The character and map list pages, which differ only in the `card_list_spec`
/// they hand in: the shared page draws the chrome, the grid of cards and the
/// modal dialogs, then routes the presses back into the game.
struct card_list_page {
    /// One card list's labels, widget ids and callbacks, so the character and
    /// map pages share one draw path.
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

    /// Draws one whole card list page and applies what the user did on it.
    /// @throws std::bad_alloc when the page allocates its view or card list.
    static void draw(core::game &game, const card_list_spec &spec);

    static void enter_character_edit(core::game &game, std::size_t index);
    static void enter_map_edit(core::game &game, std::size_t index);

    static float image_aspect(core::game &game,
                              engine::gpu::texture_id texture_id);

    static bool update_modal_fades(core::game &game, engine::ui::frame &frame,
                                   card_list_state &view);

    static void update_delete_modal(core::game &game, engine::ui::frame &frame,
                                    card_list_state &view);

    static void update_package_modals(core::game &game,
                                      engine::ui::frame &frame,
                                      card_list_state &view);

    static void collect_character_cards(core::game &game,
                                        std::vector<card_view> &cards);

    static void collect_map_cards(core::game &game,
                                  std::vector<card_view> &cards);

    static std::size_t create_character_card(core::game &game);
    static std::size_t create_map_card(core::game &game);

    static void draw_loading(engine::ui::frame &frame, const page_boxes &boxes);

    static void draw_chrome(core::game &game, engine::ui::frame &frame,
                            const page_boxes &boxes,
                            const card_list_spec &spec);

    static void draw_grid(core::game &game, engine::ui::frame &frame,
                          const page_boxes &boxes, const card_list_spec &spec,
                          const std::vector<card_view> &cards, float reveal);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARD_LIST_PAGE_H
