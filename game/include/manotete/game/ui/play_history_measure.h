#ifndef MANO_GAME_UI_PLAY_HISTORY_MEASURE_H
#define MANO_GAME_UI_PLAY_HISTORY_MEASURE_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/ui/play_view_types.h"

/// The name band a named history line reserves above its text.
#define MANO_PLAY_HISTORY_NAME_HEIGHT 28.0F
/// The gap between a line's text and the annotation under it.
#define MANO_PLAY_HISTORY_NOTICE_GAP 3.0F
/// The space one line leaves under itself before the next one starts.
#define MANO_PLAY_HISTORY_ENTRY_GAP 14.0F
/// The size of the small Play/Stop button beside one utterance.
#define MANO_PLAY_HISTORY_VOICE_BUTTON_SIZE 14
/// The height that button takes out of a row, capped by the row itself.
#define MANO_PLAY_HISTORY_VOICE_BUTTON_HEIGHT 26.0F
/// The gap between a row's text column and its voice button column.
#define MANO_PLAY_HISTORY_VOICE_COLUMN_GAP 12.0F

/// The localized AI annotations a measured history line draws under its text.
typedef struct mano_play_history_notices {
    const char *text;
    const char *voice;
    const char *text_voice;
} mano_play_history_notices_t;

/// Re-measures only the lines a revision, an id or a source hash says changed.
void mano_play_history_measure_refresh(
    const mano_play_room_t *room, const mano_frame_t *frame,
    mano_play_history_layout_view_t *layout,
    const mano_text_style_t *body_style, const mano_text_style_t *small_style,
    float text_width, const char *language, size_t language_size,
    const mano_play_history_notices_t *notices);

/// Measures one history row: its blocks, annotation and wrapped heights.
mano_play_history_layout_entry_t mano_play_history_measure_entry(
    const mano_play_history_line_t *entry, const mano_frame_t *frame,
    const mano_text_style_t *body_style, const mano_text_style_t *small_style,
    float text_width, const mano_play_history_notices_t *notices);

/// Releases the strings owned by one measured layout.
void mano_play_history_layout_release(
    const mano_play_history_layout_view_t *layout);

#endif // MANO_GAME_UI_PLAY_HISTORY_MEASURE_H
