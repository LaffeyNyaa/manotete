#ifndef MANO_GAME_UI_SCRIPT_PROPS_COLUMN_H
#define MANO_GAME_UI_SCRIPT_PROPS_COLUMN_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_script_line mano_script_line_t;

/// Top margin of the props block, shared with the column that places it.
#define MANO_SCRIPT_PROPS_MARGIN_TOP 6.0F

/// The label and dropdown boxes of one props row.
typedef struct mano_script_props_row {
    mano_rect_t label;
    mano_rect_t box;
} mano_script_props_row_t;

float mano_script_props_column_left_content_height(const mano_game_t *game);

int mano_script_props_column_music_selected(const mano_game_t *game,
                                            const mano_script_line_t *line);

int mano_script_props_column_scene_selected(const mano_game_t *game);

int mano_script_props_column_speaker_selected(const mano_game_t *game,
                                              const mano_script_line_t *line);

void mano_script_props_column_draw_music_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float y, const mano_text_style_t *label_style,
    float alpha);

void mano_script_props_column_draw_scene_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, mano_rect_t content, float y,
    const mano_text_style_t *label_style, float alpha);

void mano_script_props_column_draw_speaker_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float y, const mano_text_style_t *label_style,
    float alpha);

void mano_script_props_column_draw_dialogue_text_row(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    float alpha, mano_rect_t content, float *y);

void mano_script_props_column_draw_props(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t view,
                                         const mano_script_state_t *state,
                                         float alpha, mano_rect_t content,
                                         float *y);

/// @return Borrowed music options cached in `state`, rebuilt when the language
/// or library changes.
const mano_text_list_t *
mano_script_props_column_cached_music_options(const mano_script_state_t *state,
                                              const mano_game_t *game);

/// @return Borrowed scene options cached in `state`.
const mano_text_list_t *
mano_script_props_column_cached_scene_options(const mano_script_state_t *state,
                                              const mano_game_t *game);

/// @return Borrowed speaker options cached in `state`.
const mano_text_list_t *mano_script_props_column_cached_speaker_options(
    const mano_script_state_t *state, const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_PROPS_COLUMN_H
