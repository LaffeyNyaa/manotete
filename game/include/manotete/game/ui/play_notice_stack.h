#ifndef MANO_GAME_UI_PLAY_NOTICE_STACK_H
#define MANO_GAME_UI_PLAY_NOTICE_STACK_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/play_view_types.h"

/// A notice's box, measured before any of them is placed.
typedef struct mano_play_notice_measure {
    float inner_width;
    float text_height;
    float box_width;
    float box_height;
} mano_play_notice_measure_t;

typedef struct mano_play_notice_measure_list {
    mano_play_notice_measure_t *items;
    size_t count;
    size_t capacity;
} mano_play_notice_measure_list_t;

/// Moves one notice through fade in, hold and fade out.
void mano_play_notice_stack_advance(mano_play_ui_notice_t *notice, float dt);

/// Hands the oldest live notices beyond the count limit to their fade out.
void mano_play_notice_stack_limit(mano_play_ui_notice_list_t *notices);

/// Measures every notice once, so placing them later reuses their boxes.
mano_play_notice_measure_list_t
mano_play_notice_stack_measure(mano_frame_t *frame,
                               const mano_play_ui_notice_list_t *notices);

/// Hands the lines that fall out of the height budget to their fade out.
void mano_play_notice_stack_trim(
    mano_play_ui_notice_list_t *notices,
    const mano_play_notice_measure_list_t *measures, float budget);

/// Places one notice under the ones above it and paints it.
void mano_play_notice_stack_layout(mano_frame_t *frame,
                                   mano_play_ui_notice_t *notice,
                                   const mano_play_notice_measure_t *measure,
                                   float *next_y);

/// Drops notices that finished fading out and releases their text.
void mano_play_notice_stack_prune(mano_play_ui_notice_list_t *notices);

/// Releases the notice list's owned blocks.
void mano_play_ui_notice_list_release(mano_play_ui_notice_list_t *notices);

#endif // MANO_GAME_UI_PLAY_NOTICE_STACK_H
