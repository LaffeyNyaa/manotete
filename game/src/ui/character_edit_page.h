#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PAGE_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PAGE_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The character editor page itself: the persona box, the modal latch that
/// freezes each dialog's fade target, and the input the open dialogs hold.
struct character_edit_page {
    /// The fixed height of the persona editor: exactly `persona_box_lines`
    /// wrapped rows of the body font the shared editor paints, so a text that
    /// fits that many rows needs no scrolling.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @return Computed value in the units of the surrounding layout.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static float persona_box_height(const frame &frame);

    /// Draws the persona row: the localized label left and the fixed height
    /// editor box bound to the character right, saving on every edit like the
    /// other directly bound fields.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param entry Single element of the caller's collection, read only.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param metrics Read-only edit_metrics borrowed for the call.
    static void draw_persona_field(core::game &game, frame &frame,
                                   data::character &entry, const rect &content,
                                   const edit_metrics &metrics);

    /// Whether any dialog still holds this screen's input: open, or fading out.
    /// @param editor Editor state owning the current selection.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view Read-only view state consulted for this frame.
    /// @return True when the operation succeeded; false on refusal or failure.
    static bool dialog_blocking(core::character_editor_state &editor,
                                core::game &game, const character_state &view);

    /// Escape leaves a focused field first, then the open dropdowns.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    static void handle_edit_escape(frame &frame, character_state &view);

    /// Freezes each dialog's fade target from this frame's open flags.
    /// @param editor Editor state owning the current selection.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    static void latch_modal_targets(const core::character_editor_state &editor,
                                    const core::game &game,
                                    character_state &view);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PAGE_H
