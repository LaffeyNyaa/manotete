#ifndef MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H
#define MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H

#include <stdint.h>

#include "manotete/engine/ui/text_buffer_types.h"

/// The two clock readings the timeline caption renders, in seconds.
typedef struct mano_play_timeline_marks {
    double position;
    double duration;
} mano_play_timeline_marks_t;

/// The cached caption of one play view, rebuilt only when the integer readings
/// or the active language change.
typedef struct mano_play_timeline_caption {
    mano_text_buffer_t text;
    uint64_t key;
} mano_play_timeline_caption_t;

/// @return Borrowed NUL-terminated caption for `marks`, owned by `caption`.
const char *
mano_play_timeline_caption_text(mano_play_timeline_caption_t *caption,
                                mano_play_timeline_marks_t marks);

/// Releases the caption's allocated block.
void mano_play_timeline_caption_release(mano_play_timeline_caption_t *caption);

#endif // MANO_GAME_UI_PLAY_TIMELINE_CAPTION_H
