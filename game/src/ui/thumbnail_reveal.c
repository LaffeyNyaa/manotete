#include "manotete/game/ui/thumbnail_reveal.h"

#include "manotete/game/ui/screen.h"

float mano_advance_thumbnail_reveal(const mano_frame_t *frame,
                                    const mano_fade_t *value, bool ready,
                                    bool hold_black) {
    if (hold_black && !ready) {
        mano_fade_reset(value);
    } else {
        mano_fade_sync(value, ready);
    }

    mano_screen_advance_fade(frame, value);
    return value->current;
}
