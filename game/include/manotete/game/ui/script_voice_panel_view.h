#ifndef MANO_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H
#define MANO_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_script_line mano_script_line_t;
typedef struct mano_script_state mano_script_state_t;

#define MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE 24.0F
#define MANO_SCRIPT_VOICE_ONLINE_ROW_GAP 10.0F
#define MANO_SCRIPT_VOICE_ONLINE_ROW_HEIGHT                                    \
    (MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE + 6.0F + MANO_ROW_HEIGHT +            \
     MANO_SCRIPT_VOICE_ONLINE_ROW_GAP)
#define MANO_SCRIPT_VOICE_TONE_LABEL_COLUMN 56.0F
#define MANO_SCRIPT_VOICE_TONE_LABEL_GAP 8.0F
#define MANO_SCRIPT_VOICE_TONE_ROW_GAP 9.0F
#define MANO_SCRIPT_VOICE_TONE_ARROW_MARGIN 2.0F
#define MANO_SCRIPT_VOICE_BUTTON_GAP 8.0F
#define MANO_SCRIPT_VOICE_BUTTON_STEP                                          \
    (MANO_ROW_HEIGHT + MANO_SCRIPT_VOICE_BUTTON_GAP)
#define MANO_SCRIPT_VOICE_BUTTON_ROWS 4.0F
#define MANO_SCRIPT_VOICE_LANGUAGE_LINE_HEIGHT 22.0F
#define MANO_SCRIPT_VOICE_LANGUAGE_LINE_GAP 12.0F
#define MANO_SCRIPT_VOICE_LANGUAGE_SECTION_GAP 9.0F
#define MANO_SCRIPT_VOICE_LANGUAGE_BAND_HEIGHT                                 \
    (MANO_SCRIPT_VOICE_LANGUAGE_LINE_HEIGHT +                                  \
     MANO_SCRIPT_VOICE_LANGUAGE_LINE_GAP +                                     \
     MANO_SCRIPT_VOICE_LANGUAGE_SECTION_GAP)

/// The vertical bands the voice panel stacks, in draw order.
typedef struct mano_script_voice_panel_view_bands {
    float header;
    float online;
    float language;
    float tone;
    float buttons;
    float actions;
} mano_script_voice_panel_view_bands_t;

/// @return The measured bands in logical pixels for this frame.
mano_script_voice_panel_view_bands_t
mano_script_voice_panel_view_bands(const mano_game_t *game);

/// @return The whole column's scroll height.
float mano_script_voice_panel_view_content_height(
    mano_script_voice_panel_view_bands_t bands);

/// @return The language the selected line's speaker synthesizes in, borrowed.
const char *
mano_script_voice_panel_view_speaker_language(const mano_game_t *game,
                                              const mano_script_line_t *line);

/// Draws both online rows, which share one config button width.
void mano_script_voice_panel_view_draw_online_rows(
    const mano_frame_t *frame, const mano_game_t *game, float alpha,
    const mano_script_state_t *state, mano_rect_t content, float top);

/// Draws the tone row, its label and its dropdown.
void mano_script_voice_panel_view_draw_tone_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float top, float alpha);

/// Draws the four generation buttons and the voice actions under them.
void mano_script_voice_panel_view_draw_voice_buttons(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float top, float alpha);

#endif // MANO_GAME_UI_SCRIPT_VOICE_PANEL_VIEW_H
