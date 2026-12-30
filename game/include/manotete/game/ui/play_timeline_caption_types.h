#ifndef MANO_GAME_UI_PLAY_TIMELINE_CAPTION_TYPES_H
#define MANO_GAME_UI_PLAY_TIMELINE_CAPTION_TYPES_H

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

#endif // MANO_GAME_UI_PLAY_TIMELINE_CAPTION_TYPES_H
