#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H

namespace manotete::game::ui {
inline constexpr float body_gap = 12.0F;

inline constexpr float message_gap = 16.0F;

/// The top edge of every block on the character edit page, in page content
/// coordinates, and the height the page scroll area spans.
struct edit_metrics {
    float name_top = 0.0F;
    float color_top = 0.0F;
    float gender_top = 0.0F;
    float tts_top = 0.0F;

    /// Top edge of the voice configuration button row that opens the tone
    /// dialog.
    float tone_top = 0.0F;

    /// Top edge of the preset field row that opens the preset modal.
    float presets_top = 0.0F;

    /// Top edge of the persona box, taller than one field row.
    float persona_top = 0.0F;

    float section_top = 0.0F;
    float grid_top = 0.0F;
    float grid_height = 0.0F;
    float message_top = 0.0F;
    float content_height = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H
