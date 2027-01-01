#include "manotete/game/ui/play_timeline_caption.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/play_shared.h"

const char *
mano_play_timeline_caption_text(mano_play_timeline_caption_t *caption,
                                mano_play_timeline_marks_t marks) {
    if (caption == NULL) {
        return "";
    }

    const int shown_position = (int)marks.position;
    const int shown_duration = (int)marks.duration;
    uint64_t key = mano_play_label_key_seed();

    key = mano_play_label_key_text(
        key, mano_locale_language(mano_locale_instance()),
        strlen(mano_locale_language(mano_locale_instance())));

    key = mano_play_label_key_value(key, (uint64_t)(uint32_t)shown_position);
    key = mano_play_label_key_value(key, (uint64_t)(uint32_t)shown_duration);

    if (caption->key != key) {
        if (mano_play_text_format(&caption->text, "playTimeline",
                                  shown_position, shown_duration) == MANO_OK) {
            caption->key = key;
        }
    }

    return mano_play_text_cstr(&caption->text);
}

void mano_play_timeline_caption_release(mano_play_timeline_caption_t *caption) {
    if (caption == NULL) {
        return;
    }

    mano_play_text_release(&caption->text);
    caption->key = 0;
}
