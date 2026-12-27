#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H

#include <cstddef>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The expression modal: its measured body, the sprite preview and controls the
/// player edits, and the add and edit transitions the card grid opens.
struct character_edit_expressions_modal {
    /// Height of the sprite preview box above the modal's controls.
    static constexpr float expression_preview_height = 220.0F;

    /// Width of the expression modal, fixed so its sprite preview keeps one
    /// ratio.
    static constexpr float expression_panel_width = 460.0F;

    /// Pure measurements of the expression modal, shared by its draw passes.
    struct expression_modal_layout {
        float message_line = 0.0F;
        float alpha = 0.0F;
        modal_list_layout list;
    };

    /// The name row and preview anchor of the expression editor, bundled so the
    /// two adjacent floats cannot trade places at a call site.
    struct name_preview_row {
        float track_width;
        float row_top;
    };

    /// Measures the modal body from the fonts the current bake provides.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param has_message True to reserve a message line; false to leave it
    /// off.
    /// @return The message line height, modal alpha and list layout.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static expression_modal_layout measure(const frame &frame,
                                           bool has_message);

    /// Draws the name field and the sprite preview under it.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param row The name row and preview anchor for this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param editor Editor state owning the current selection.
    static void draw_name_and_preview(core::game &game, frame &frame,
                                      const rect &content,
                                      const name_preview_row &row, float alpha,
                                      core::character_editor_state &editor);

    /// Draws the import button, the non-humanoid toggle and the message line.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param track_width Width of a content row, gutter free.
    /// @param preview_bottom Lower edge of the sprite preview box.
    /// @param metrics The modal layout measured for this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param editor Editor state owning the current selection.
    static void draw_controls(core::game &game, frame &frame,
                              const rect &content, float track_width,
                              float preview_bottom,
                              const expression_modal_layout &metrics,
                              float alpha,
                              core::character_editor_state &editor);

    /// Draws the footer and applies or cancels the modal when it answers.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param footer_top Top edge of the footer row.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    static void draw_footer(frame &frame, core::game &game, const rect &content,
                            float footer_top, float alpha, bool ready);

    /// Opens the modal on a new or an existing expression.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param is_new True to add an expression; false to edit one.
    /// @param index Zero-based index into the surrounding list.
    static void open(core::game &game, character_state &view, bool is_new,
                     std::size_t index);

    /// Closes the modal, dropping the draft it held.
    /// @param game Game services supplying state, settings and engine handles.
    static void close(core::game &game);

    /// Stores the draft as a new expression or over the edited one, and closes
    /// the modal once it saved.
    /// @param game Game services supplying state, settings and engine handles.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void apply(core::game &game);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H
