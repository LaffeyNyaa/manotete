#include "manotete/game/ui/character_edit_presets_commit.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static void set_message(mano_game_t *game, const char *key, size_t key_size) {
    const char *message = mano_locale_tr(mano_locale_instance(), key, key_size);

    mano_screen_store_text(
        mano_game_character_editor(game)->presets_message,
        sizeof(mano_game_character_editor(game)->presets_message), message,
        message != NULL ? strlen(message) : 0U);
}

static const char *field(const mano_preset_t *preset, int part) {
    const char *value = part == 0   ? preset->name
                        : part == 1 ? preset->text
                                    : preset->voice;

    return value != NULL ? value : "";
}

bool mano_character_edit_presets_valid(const mano_game_t *game,
                                       const mano_character_t *entry) {
    if (mano_character_preset_count(entry) > MANO_MAX_PRESETS) {
        set_message(game, "presetsErrorLimit",
                    sizeof("presetsErrorLimit") - 1U);

        return false;
    }

    const size_t count = mano_character_preset_count(entry);
    char **folded = calloc(count > 0U ? count : 1U, sizeof(*folded));

    if (folded == NULL) {
        return false;
    }

    size_t folded_count = 0U;
    bool valid = true;

    for (size_t index = 0U; index < count; ++index) {
        const mano_preset_t *item =
            mano_character_preset_const_at(entry, index);

        const char *name = field(item, 0);
        const char *text = field(item, 1);
        const mano_text_result_t trimmed = mano_name_trim(name, strlen(name));

        if (trimmed.status != MANO_OK || trimmed.text == NULL ||
            trimmed.text[0] == '\0') {
            free(trimmed.text);

            set_message(game, "presetsErrorNameEmpty",
                        sizeof("presetsErrorNameEmpty") - 1U);

            valid = false;
            break;
        }

        if (strlen(trimmed.text) > MANO_PRESET_NAME_CAPACITY) {
            free(trimmed.text);

            set_message(game, "presetsErrorNameLong",
                        sizeof("presetsErrorNameLong") - 1U);

            valid = false;
            break;
        }

        const mano_text_result_t unique =
            mano_name_folded(trimmed.text, strlen(trimmed.text));

        free(trimmed.text);

        if (unique.status != MANO_OK || unique.text == NULL) {
            free(unique.text);
            valid = false;
            break;
        }

        for (size_t prior = 0U; prior < folded_count; ++prior) {
            if (strcmp(folded[prior], unique.text) == 0) {
                free(unique.text);

                set_message(game, "presetsErrorNameTaken",
                            sizeof("presetsErrorNameTaken") - 1U);

                valid = false;
                break;
            }
        }

        if (!valid) {
            free(unique.text);
            break;
        }

        folded[folded_count++] = unique.text;

        const mano_text_result_t speech = mano_name_trim(text, strlen(text));

        const bool empty = speech.status != MANO_OK || speech.text == NULL ||
                           speech.text[0] == '\0';

        const bool too_long = strlen(text) > MANO_PRESET_TEXT_CAPACITY;
        free(speech.text);

        if (empty) {
            set_message(game, "presetsErrorSpeechEmpty",
                        sizeof("presetsErrorSpeechEmpty") - 1U);

            valid = false;
            break;
        }

        if (too_long) {
            set_message(game, "presetsErrorSpeechLong",
                        sizeof("presetsErrorSpeechLong") - 1U);

            valid = false;
            break;
        }
    }

    for (size_t index = 0U; index < folded_count; ++index) {
        free(folded[index]);
    }

    free(folded);
    return valid;
}

void mano_character_edit_remove_voice_file(const mano_game_t *game,
                                           const char *relative,
                                           size_t relative_size) {
    if (relative == NULL || relative_size == 0U) {
        return;
    }

    const mano_text_result_t path =
        mano_store_path(mano_game_data(game), relative, relative_size);

    if (path.status == MANO_OK && path.text != NULL) {
        (void)mano_file_io_remove_quiet(path.text, strlen(path.text));
    }

    free(path.text);
}

void mano_character_edit_remove_unreferenced_voices(
    const mano_game_t *game, const mano_character_t *entry,
    const mano_text_list_t *candidates) {
    if (candidates == NULL) {
        return;
    }

    for (size_t index = 0U; index < candidates->count; ++index) {
        const char *relative = candidates->items[index];

        if (relative == NULL || relative[0] == '\0') {
            continue;
        }

        if (entry->voice != NULL && strcmp(relative, entry->voice) == 0) {
            continue;
        }

        bool referenced = false;

        for (size_t preset = 0U; preset < mano_character_preset_count(entry);
             ++preset) {
            const mano_preset_t *item =
                mano_character_preset_const_at(entry, preset);

            if (item->voice != NULL && strcmp(relative, item->voice) == 0) {
                referenced = true;
                break;
            }
        }

        if (!referenced) {
            mano_character_edit_remove_voice_file(game, relative,
                                                  strlen(relative));
        }
    }
}

void mano_character_edit_presets_snapshot_store(const mano_game_t *game,
                                                const mano_character_t *entry) {
    mano_text_list_t *snapshot =
        &mano_game_character_editor(game)->presets_snapshot;

    mano_text_list_clear(snapshot);

    for (size_t index = 0U; index < mano_character_preset_count(entry);
         ++index) {
        const mano_preset_t *item =
            mano_character_preset_const_at(entry, index);

        for (int part = 0; part < 3; ++part) {
            const char *value = field(item, part);
            (void)mano_text_list_push(snapshot, value, strlen(value));
        }
    }
}

void mano_character_edit_presets_snapshot_restore(const mano_game_t *game,
                                                  mano_character_t *entry) {
    const mano_text_list_t *snapshot =
        &mano_game_character_editor(game)->presets_snapshot;

    while (mano_character_preset_count(entry) > 0U) {
        (void)mano_character_preset_remove(entry, 0U);
    }

    const size_t count = snapshot->count / 3U;

    for (size_t index = 0U; index < count; ++index) {
        mano_preset_t *item = mano_character_preset_add(entry);

        if (item == NULL) {
            break;
        }

        const char *name = snapshot->items[index * 3U];
        const char *text = snapshot->items[index * 3U + 1U];
        const char *voice = snapshot->items[index * 3U + 2U];
        char *owned_name = mano_ui_text_duplicate(name, strlen(name));
        char *owned_text = mano_ui_text_duplicate(text, strlen(text));
        char *owned_voice = mano_ui_text_duplicate(voice, strlen(voice));

        if (owned_name == NULL || owned_text == NULL || owned_voice == NULL) {
            free(owned_name);
            free(owned_text);
            free(owned_voice);
            break;
        }

        free(item->name);
        free(item->text);
        free(item->voice);
        item->name = owned_name;
        item->text = owned_text;
        item->voice = owned_voice;
    }
}

size_t mano_character_edit_presets_snapshot_count(const mano_game_t *game) {
    return mano_game_character_editor(game)->presets_snapshot.count / 3U;
}

void mano_character_edit_open_presets_modal(const mano_game_t *game,
                                            const mano_frame_t *frame) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL || editor->presets_modal_open) {
        return;
    }

    mano_character_state_t *view = mano_game_character_view(game);

    if (view != NULL && view->preset_preview != NULL) {
        mano_voice_preview_stop(view->preset_preview);
        free(view->preset_preview_source);
        view->preset_preview_source = NULL;
    }

    mano_character_edit_presets_snapshot_store(game, entry);
    mano_text_list_clear(&editor->presets_created_voices);
    editor->presets_message[0] = '\0';
    editor->presets_modal_open = true;

    if (view != NULL) {
        view->preset_index = 0U;
    }

    mano_scroll_widget_reset(mano_frame_scrolling(frame),
                             mano_widget_key("presets-scroll", 14U));

    mano_character_edit_reset_preset_editors(frame);
}
