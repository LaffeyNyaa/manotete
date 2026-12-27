#ifndef MANOTETE_GAME_UI_CARD_GRID_DRAWER_H
#define MANOTETE_GAME_UI_CARD_GRID_DRAWER_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/card_surface_types.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
/// Paints one card through the shared card surface — face, image, feedback,
/// name bar and, for the add card, the plus mark — all from one geometry so
/// the parts can never land on different rects again.
struct card_grid_drawer {
    /// The widgets of one card that keep their own hover and press state.
    enum class card_widget : std::uint8_t { Body, Delete, Plus, Count };

    /// Keys one card widget by list family and index, so the grid does not
    /// build a temporary name string for every visible card each frame.
    /// @param family Card family name selecting the displayed collection.
    /// @param index Zero-based index into the surrounding list.
    /// @param part Borrowed card_widget supplied by the caller.
    static engine::ui::widget_id card_widget_key(std::string_view family,
                                                 std::size_t index,
                                                 card_widget part);

    /// The box the card at `index` occupies inside a grid laid out over `area`.
    /// @param area Screen rectangle in logical pixels.
    /// @param index Zero-based index into the surrounding list.
    /// @param columns Count or index used by columns.
    /// @param style Visual style constants applied to the drawn widget.
    static engine::ui::rect card_slot(const engine::ui::rect &area,
                                      std::size_t index, std::size_t columns,
                                      const card_grid_style &style);

    static void draw_card_frame(engine::ui::frame &frame,
                                const card_geometry &geometry,
                                const card_view &card,
                                engine::ui::widget_state &state, float opacity,
                                bool plus);

    /// Tracks which slot the pointer is over while a card is dragged, then
    /// animates the rows the remaining cards slide into.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void sync_drag_slots(engine::ui::frame &frame,
                                const std::vector<card_view> &cards,
                                reorder_list_view *reorder,
                                const engine::ui::rect &area,
                                const card_grid_style &style,
                                std::size_t columns, bool dragging,
                                std::optional<std::size_t> dragged);

    /// The delete cross keeps its own press, so a release over it deletes the
    /// card instead of opening it.
    static void handle_delete_press(engine::ui::frame &frame,
                                    engine::ui::widget_id delete_id,
                                    bool over_delete, bool dragging,
                                    std::size_t index,
                                    card_grid_result &result);

    /// Draws one card of the grid and routes its press, release and long press,
    /// which either opens the card, starts a drag or deletes it.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_grid_card(engine::ui::frame &frame,
                               std::string_view family, std::size_t index,
                               const card_view &card,
                               const engine::ui::rect &box,
                               reorder_list_view *reorder, bool dragging,
                               bool &touch_started, card_grid_result &result,
                               float opacity);

    /// The add card always sits after the last card, so it never takes part in
    /// the reorder.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_plus_card(engine::ui::frame &frame,
                               std::string_view family,
                               const engine::ui::rect &area, std::size_t count,
                               std::size_t columns,
                               const card_grid_style &style,
                               std::string_view plus_label, bool dragging,
                               card_grid_result &result, float opacity);

    /// The held card floats above the remaining rows, drawn last at the
    /// pointer.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_dragged_card(engine::ui::frame &frame,
                                  std::string_view family,
                                  const card_view &card, std::size_t index,
                                  reorder_list_view &reorder,
                                  const card_grid_style &style, float opacity);

    /// A drag that ended over a card reports the move, and one released without
    /// moving reports the card it started on.
    static void apply_drop_result(reorder_list_view &reorder,
                                  const std::vector<card_view> &cards,
                                  card_grid_result &result);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARD_GRID_DRAWER_H
