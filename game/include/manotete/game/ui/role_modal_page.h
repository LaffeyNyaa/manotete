#ifndef MANOTETE_GAME_UI_ROLE_MODAL_PAGE_H
#define MANOTETE_GAME_UI_ROLE_MODAL_PAGE_H

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The new-game role dialogs: the prepared role list with its unique column,
/// the add dialog that picks the next role, and the fades both close through.
struct role_modal_page {
    static constexpr float role_panel_width = 560.0F;
    static constexpr float role_add_width = 460.0F;
    static constexpr float role_header_height = 36.0F;
    static constexpr float role_row_height = 32.0F;
    static constexpr float role_row_pitch = 40.0F;
    static constexpr float role_empty_height = 29.0F;
    static constexpr float role_action_width = 76.0F;
    static constexpr float role_drop_width = 32.0F;
    static constexpr float role_drop_height = 26.0F;
    static constexpr float footer_gap = 16.0F;
    static constexpr float role_first_gap = 8.0F;

    /// The shared column metrics one role row draws against.
    struct role_row_layout {
        float name_width;
        float rows_top;
        float width;
        float opacity;
    };

    /// @param game Game services supplying state, settings and engine handles.
    /// @param id Identifier of the character the role refers to.
    /// @return The matching character, or nullptr when the library lost it.
    static const data::character *find_character(core::game &game,
                                                 std::string_view id);

    /// @param game Game services supplying state, settings and engine handles.
    /// @return Indices of the characters the prepared list does not hold yet.
    /// @throws std::bad_alloc when the candidate list grows.
    static std::vector<std::size_t> role_candidates(core::game &game);

    /// Restores the prepared snapshot when the list was cancelled and then
    /// drops both role dialogs.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    static void release_role_list_modal(core::game &game,
                                        new_game_state &state);

    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param layout Precomputed boxes and metrics for this frame.
    /// @param index Zero-based index into the surrounding list.
    /// @return True when the drop button of the row was pressed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool draw_role_row(core::game &game, frame &frame,
                              const rect &content,
                              const role_row_layout &layout, std::size_t index);

    /// Applies the role list result: a removal wins over the footer buttons.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param ready True when the action is enabled and acknowledged.
    /// @param removed Borrowed std::optional<std::size_t> supplied by the
    /// caller.
    /// @param action Dialog action returned by the modal for the caller to
    /// apply.
    static void apply_role_modal_result(core::game &game, bool ready,
                                        std::optional<std::size_t> removed,
                                        dialog_action action);

    /// Starts fading the add dialog out, keeping its state until the fade ends.
    /// @param state Mutable state updated during the call.
    static void begin_close_role_add_modal(new_game_state &state);

    /// Drops the add dialog and resets the choice it held.
    /// @param state Mutable state updated during the call.
    static void release_role_add_modal(new_game_state &state);

    /// Opens the add-role dialog fresh on the first candidate.
    /// @param state Mutable state updated during the call.
    static void open_role_add(new_game_state &state);

    /// Draws the role list's column captions and the Add button that opens the
    /// add dialog, above the scrolling rows.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param header_top Scalar value in header top, in the units of the
    /// surrounding layout.
    /// @param name_width Scalar value in name width, in the units of the
    /// surrounding layout.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_role_list_header(frame &frame, core::game &game,
                                      new_game_state &state,
                                      const rect &content, float header_top,
                                      float name_width, float opacity);

    /// Draws the add dialog itself and stores the choice it ends on.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_role_add_popup(frame &frame, core::game &game,
                                    new_game_state &state, float opacity,
                                    bool ready);

  private:
    /// Draws the add dialog's footer and adds the picked role when it answers.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param state Mutable state updated during the call.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param candidates Indices of the characters the list does not hold yet.
    /// @param characters Characters of the library the dialog picks from.
    /// @param choice Dropdown state the field reports back.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    /// @return True while the dialog stays open; false once it added a role or
    /// was cancelled.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static bool draw_role_add_footer(
        frame &frame, core::game &game, new_game_state &state,
        const rect &content, const std::vector<std::size_t> &candidates,
        const std::vector<data::character> &characters,
        const dropdown_state &choice, float opacity, bool ready);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ROLE_MODAL_PAGE_H
