#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H

#include <cstddef>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_terms_internal_types.h"
#include "manotete/game/ui/modal_metrics.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The terminology modal: the pair rows it edits, the add and delete buttons
/// around them, and the notice a full or empty list shows.
struct character_edit_terms_modal {
    /// Measures the row pitch, the button widths and the list layout.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param count Number of term rows the character holds.
    /// @return The measured layout of the whole modal.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static terms_layout measure(const frame &frame, std::size_t count);

    /// Draws the add button and the two column captions.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param metrics The modal layout measured for this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param at_capacity True when the list already holds the maximum.
    /// @param entry Single element of the caller's collection, read only.
    static void draw_header(frame &frame, const rect &content,
                            const terms_layout &metrics, float alpha,
                            bool at_capacity, data::character &entry);

    /// Draws every term row and removes the one whose delete button answered.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param entry Single element of the caller's collection, read only.
    /// @param list_box Rectangle the scrolling row list occupies.
    /// @param metrics The modal layout measured for this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    static void draw_rows(frame &frame, core::game &game,
                          data::character &entry, const rect &list_box,
                          const terms_layout &metrics, float alpha);

    /// Draws the hint a full or empty list shows under the rows.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param list_box Rectangle the scrolling row list occupies.
    /// @param metrics The modal layout measured for this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    static void draw_notice(frame &frame, const rect &list_box,
                            const terms_layout &metrics, float alpha);

    /// Draws the footer and confirms or cancels the modal when it answers.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param layout The list layout the footer hangs from.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    static void draw_footer(frame &frame, core::game &game, const rect &content,
                            const modal_list_layout &layout, float alpha,
                            bool ready);

    /// Draws one term row and reports whether its delete button answered.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param entry Single element of the caller's collection, read only.
    /// @param index Zero-based index into the surrounding list.
    /// @param row Row rectangle in logical pixels.
    /// @param metrics The widths and fade of this row.
    /// @return True when the operation succeeded; false on refusal or failure.
    static bool draw_term_row(frame &frame, data::character &entry,
                              std::size_t index, const rect &row,
                              const term_row_metrics &metrics);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H
