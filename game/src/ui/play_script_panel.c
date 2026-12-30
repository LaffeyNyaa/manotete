#include "manotete/game/ui/play_script_panel.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/play/driver_types.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_shared.h"

#define MANO_PLAY_SCRIPT_REFRESH_INTERVAL 0.25F

static void play_text_list_release(mano_text_list_t *list) {
    mano_text_list_destroy(list);
}

const char *mano_play_script_panel_status(const mano_play_script_entry_t *entry,
                                          const char *playing,
                                          size_t playing_size, size_t *size) {
    *size = 0U;

    if (entry == NULL) {
        return NULL;
    }

    const char *status = NULL;

    if (playing_size > 0U && playing != NULL && entry->name != NULL &&
        strcmp(entry->name, playing) == 0) {
        status = mano_play_tr("playScriptStatusPlaying");
    } else if (entry->uploading) {
        status = mano_play_tr("playScriptStatusUploading");
    } else if (!entry->added) {
        status = mano_play_tr("playScriptStatusNotAdded");
    } else if (!entry->published) {
        status = mano_play_tr("playScriptStatusNotPublished");
    } else if (!entry->synced) {
        status = mano_play_tr("playScriptStatusSyncing");
    } else {
        status = mano_play_tr("playScriptStatusReady");
    }

    *size = strlen(status);
    return status;
}

void mano_play_script_panel_refresh_library_options(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver) {
    mano_play_text_list_t library_source;
    memset(&library_source, 0, sizeof(library_source));
    mano_play_room_driver_script_library(driver, &library_source);

    mano_text_list_t library;
    mano_text_list_init(&library);

    for (size_t index = 0U; index < library_source.count; ++index) {
        (void)mano_text_list_push(&library, library_source.items[index],
                                  strlen(library_source.items[index]));
    }

    for (size_t index = 0U; index < library_source.count; ++index) {
        free(library_source.items[index]);
    }

    free(library_source.items);

    mano_play_script_entry_list_t added;
    memset(&added, 0, sizeof(added));
    mano_play_room_driver_script_added(driver, &added);

    for (size_t index = library.count; index > 0U; --index) {
        const char *name = library.items[index - 1U];

        for (size_t entry = 0U; entry < added.count; ++entry) {
            const char *added_name = added.items[entry].name;

            if (added_name != NULL && strcmp(name, added_name) == 0) {
                mano_text_list_remove_at(&library, index - 1U);
                break;
            }
        }
    }

    mano_play_script_entry_list_destroy(&added);

    if (state->add_choice.size != 0U &&
        !mano_text_list_contains(&library,
                                 mano_play_text_cstr(&state->add_choice),
                                 state->add_choice.size)) {
        mano_play_text_clear(&state->add_choice);
    }

    play_text_list_release(&state->library_options);
    state->library_options = library;
}

void mano_play_script_panel_refresh_teleport_options(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver) {
    mano_play_text_list_t scenes;
    memset(&scenes, 0, sizeof(scenes));
    mano_play_room_driver_script_teleport_scenes(driver, &scenes);

    mano_text_list_t options;
    mano_text_list_init(&options);
    const char *none_label = mano_play_tr("playScriptTeleportNone");
    (void)mano_text_list_push(&options, none_label, strlen(none_label));

    for (size_t index = 0U; index < scenes.count; ++index) {
        (void)mano_text_list_push(&options, scenes.items[index],
                                  strlen(scenes.items[index]));

        free(scenes.items[index]);
    }

    free(scenes.items);

    play_text_list_release(&state->teleport_options);
    state->teleport_options = options;

    const int last = (int)scenes.count - 1;

    if (last < 0) {
        state->has_teleport = false;
        state->teleport = 0;
    } else if (state->has_teleport && state->teleport > last) {
        state->teleport = last;
    }

    state->teleport_built = true;
}

void mano_play_script_panel_refresh_entries(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver) {
    mano_play_script_entry_list_destroy(&state->entries);
    memset(&state->entries, 0, sizeof(state->entries));
    mano_play_room_driver_script_added(driver, &state->entries);

    if (mano_play_room_driver_script_playing(driver)) {
        const mano_text_result_t playing =
            mano_play_room_driver_script_playing_name(driver);

        if (playing.status == MANO_OK && playing.text != NULL) {
            (void)mano_play_text_set(&state->playing_name, playing.text,
                                     strlen(playing.text));
        } else {
            mano_play_text_clear(&state->playing_name);
        }

        free(playing.text);
    } else {
        mano_play_text_clear(&state->playing_name);
    }

    // The selection follows the room: a script removed after it was picked
    // must not keep its details, and the first script of an empty selection
    // opens without a click.
    bool found = false;

    for (size_t index = 0U; index < state->entries.count; ++index) {
        const char *name = state->entries.items[index].name;

        if (name != NULL &&
            strcmp(name, mano_play_text_cstr(&state->selected)) == 0) {
            found = true;
            break;
        }
    }

    if (!found) {
        mano_play_text_clear(&state->selected);

        if (state->entries.count > 0U && state->entries.items[0].name != NULL) {
            const char *name = state->entries.items[0].name;
            (void)mano_play_text_set(&state->selected, name, strlen(name));
        }
    }

    state->refresh_delay = MANO_PLAY_SCRIPT_REFRESH_INTERVAL;
    state->entries_valid = true;
}

void mano_play_script_panel_state_release(
    mano_play_script_panel_state_t *state) {
    play_text_list_release(&state->library_options);
    play_text_list_release(&state->teleport_options);
    mano_play_script_entry_list_destroy(&state->entries);
    memset(&state->entries, 0, sizeof(state->entries));
    mano_play_text_release(&state->selected);
    mano_play_text_release(&state->add_choice);
    mano_play_text_release(&state->playing_name);
    mano_play_text_release(&state->counts);
    mano_play_text_release(&state->feedback);
    mano_play_text_release(&state->voice_status_text);
    mano_play_text_release(&state->voice_status_next);
}
