#ifndef MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H
#define MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H

#include <stdint.h>

#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/ui/play_timeline_caption_types.h"

/// @return Borrowed NUL-terminated caption for `marks`, owned by `caption`.
const char *
mano_play_timeline_caption_text(mano_play_timeline_caption_t *caption,
                                mano_play_timeline_marks_t marks);

/// Releases the caption's allocated block.
void mano_play_timeline_caption_release(mano_play_timeline_caption_t *caption);

#endif // MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H
