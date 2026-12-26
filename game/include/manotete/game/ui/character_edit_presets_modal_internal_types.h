#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::game::ui {
/// Width of the presets modal, fixed so its two columns never change share.
inline constexpr float presets_panel_width = 760.0F;

/// The share of the modal body the name list takes, the detail pane keeping
/// the rest.
inline constexpr float presets_list_share = 0.34F;

/// The gap between the name list and the detail pane.
inline constexpr float presets_column_gap = 20.0F;

/// The rows the speech editor prefers, and the fewest it shrinks to before the
/// dialog itself starts giving way.
inline constexpr std::size_t presets_speech_lines = 8;

inline constexpr std::size_t presets_speech_min_lines = 3;

/// The gap between the dialog's content edge and the modal body.
inline constexpr float presets_body_gap = 14.0F;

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_TYPES_H
