#ifndef MANOTETE_GAME_UI_PRESETS_MODAL_PAGE_H
#define MANOTETE_GAME_UI_PRESETS_MODAL_PAGE_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

/// The body and footer of the presets modal: the slot that keeps the selected
/// preset inside the list, the measured heights of the two columns, and the
/// confirm and cancel that leave it.
struct presets_modal_page {
    /// Width of the presets modal, fixed so its two columns never change share.
    static constexpr float presets_panel_width = 760.0F;

    /// The share of the modal body the name list takes, the detail pane keeping
    /// the rest.
    static constexpr float presets_list_share = 0.34F;

    /// The gap between the name list and the detail pane.
    static constexpr float presets_column_gap = 20.0F;

    /// The rows the speech editor prefers, and the fewest it shrinks to before
    /// the dialog itself starts giving way.
    static constexpr std::size_t presets_speech_lines = 8;

    static constexpr std::size_t presets_speech_min_lines = 3;

    /// The gap between the dialog's content edge and the modal body.
    static constexpr float presets_body_gap = 14.0F;

    /// The heights the presets modal's body is laid out from; the speech box
    /// shrinks before the dialog itself does, so the footer never leaves the
    /// screen.
    struct presets_modal_metrics {
        float line = 0.0F;
        float height = 0.0F;
        float detail_min = 0.0F;
    };

    /// Where the footer sits and where its optional message line sits above it.
    struct preset_footer_place {
        float top = 0.0F;
        float message_top = 0.0F;
        float line = 0.0F;
    };

    /// Keeps the selected preset inside the list, which the rows themselves can
    /// shrink below the stored selection.
    /// @param entry Single element of the caller's collection, read only.
    /// @param view View state read and updated for this frame.
    static void clamp_preset_index(data::character &entry,
                                   character_state &view);

    /// Measures the modal from the fonts the current bake provides.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param ceiling Tallest the modal may be before it leaves the screen.
    /// @return The measured line height, height and minimum detail height.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static presets_modal_metrics measure_modal(frame &frame, float ceiling);

    /// Draws the name list and the detail pane of the selected preset.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param entry Single element of the caller's collection, read only.
    /// @param view View state read and updated for this frame.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param body_top Top edge of the modal body, below the title bar.
    /// @param body_bottom Lower edge of the modal body, above the message line.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    /// @param detail_room True to enable detail room; false to leave it off.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_body(core::game &game, frame &frame,
                          data::character &entry, character_state &view,
                          const rect &content, float body_top,
                          float body_bottom, float alpha, bool ready,
                          bool detail_room);

    /// Draws the optional message line and the footer, and applies or cancels
    /// the modal when it answers.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param message Borrowed UTF-8 text; must outlive the call.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param place Where the footer and its message line sit this frame.
    /// @param alpha Clamped alpha in 0 to 1.
    /// @param ready True when the action is enabled and acknowledged.
    static void draw_footer(core::game &game, frame &frame,
                            std::string_view message, const rect &content,
                            const preset_footer_place &place, float alpha,
                            bool ready);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PRESETS_MODAL_PAGE_H
