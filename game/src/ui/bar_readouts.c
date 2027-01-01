#include "manotete/game/ui/bar_readouts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/state_script.h"

struct mano_bar_readouts {
    mano_label_cache_t *scene;
    mano_label_cache_t *line;
};

mano_bar_readouts_t *mano_bar_readouts_instance(void) {
    static mano_bar_readouts_t *readouts = NULL;

    if (readouts == NULL) {
        readouts = calloc(1U, sizeof(*readouts));

        if (readouts == NULL) {
            return NULL;
        }

        readouts->scene = mano_label_cache_create();
        readouts->line = mano_label_cache_create();

        if (readouts->scene == NULL || readouts->line == NULL) {
            mano_bar_readouts_destroy(readouts);
            return NULL;
        }
    }

    return readouts;
}

void mano_bar_readouts_destroy(mano_bar_readouts_t *readouts) {
    if (readouts == NULL) {
        return;
    }

    mano_label_cache_destroy(readouts->scene);
    mano_label_cache_destroy(readouts->line);
    free(readouts);
}

const char *mano_bar_readouts_text(mano_bar_readouts_t *readouts,
                                   bool scene_row, size_t index, size_t total) {
    if (readouts == NULL) {
        return NULL;
    }

    mano_label_cache_t *slot = scene_row ? readouts->scene : readouts->line;
    const mano_locale_t *locale = mano_locale_instance();
    const char *language = mano_locale_language(locale);

    uint64_t key = mano_label_key_seed();
    key = mano_label_key_text(key, language, strlen(language));
    key = mano_label_key_value(key, scene_row ? 1U : 0U);
    key = mano_label_key_value(key, index);
    key = mano_label_key_value(key, total);

    if (!mano_label_cache_matches(slot, key)) {
        const char *label = mano_locale_tr(
            locale, scene_row ? "scriptSceneLabel" : "scriptDialogueLabel",
            scene_row ? (sizeof("scriptSceneLabel") - 1U)
                      : (sizeof("scriptDialogueLabel") - 1U));

        const size_t shown = total == 0U ? 0U : index + 1U;
        char formatted[256];

        const int used = snprintf(formatted, sizeof(formatted), "%zu/%zu %s",
                                  shown, total, label == NULL ? "" : label);

        if (used < 0) {
            return NULL;
        }

        const size_t size = (size_t)used < sizeof(formatted)
                                ? (size_t)used
                                : sizeof(formatted) - 1U;

        if (mano_label_cache_store(slot, key, formatted, size) != MANO_OK) {
            return NULL;
        }
    }

    return mano_label_cache_text(slot);
}

const char *mano_bar_readouts_readout(const mano_script_state_t *state,
                                      const mano_script_document_t *script,
                                      const mano_script_scene_entry_t *scene,
                                      bool scene_row) {
    if (scene_row && script == NULL) {
        return "";
    }

    size_t index = 0U;
    size_t total = 0U;

    if (scene_row) {
        index = state->scene_index;
        total = script->scenes.count;
    } else {
        index = state->line_index;
        total = scene == NULL ? 0U : scene->lines.count;
    }

    return mano_bar_readouts_text(mano_bar_readouts_instance(), scene_row,
                                  index, total);
}
