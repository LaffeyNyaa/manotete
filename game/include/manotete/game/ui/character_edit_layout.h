#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H

namespace manotete::game::ui {
inline constexpr float body_gap = 12.0f;

inline constexpr float message_gap = 16.0f;

/** The top edge of every block on the character edit page, in page content
    coordinates, and the height the page scroll area spans. */
struct edit_metrics {
    float name_top = 0.0f;
    float color_top = 0.0f;
    float gender_top = 0.0f;
    float humanoid_top = 0.0f;
    float tts_top = 0.0f;

    /** Top edge of the preset field row that opens the preset modal. */
    float presets_top = 0.0f;

    /** Top edge of the persona box, taller than one field row. */
    float persona_top = 0.0f;

    float section_top = 0.0f;
    float grid_top = 0.0f;
    float grid_height = 0.0f;
    float voice_top = 0.0f;
    float fish_id_top = 0.0f;
    float content_height = 0.0f;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_LAYOUT_H
