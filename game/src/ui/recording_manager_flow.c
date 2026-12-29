#include "manotete/game/ui/recording_manager_flow.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/recording_manager_shared.h"

static bool mano_recording_set_owned(char **slot, const char *value,
                                     size_t size) {
    if (*slot != NULL && strcmp(*slot, value) == 0) {
        return true;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return false;
    }

    if (size != 0U) {
        memcpy(copy, value, size);
    }

    copy[size] = '\0';
    free(*slot);
    *slot = copy;
    return true;
}

static const char *
mano_recording_error_title(mano_recording_manager_action_t action) {
    switch (action) {
    case MANO_RECORDING_MANAGER_ACTION_RENAME:
        return "recordingRenameTitle";
    case MANO_RECORDING_MANAGER_ACTION_DELETE:
        return "commonDelete";
    case MANO_RECORDING_MANAGER_ACTION_IMPORT:
        return "dialogImportTitle";
    case MANO_RECORDING_MANAGER_ACTION_EXPORT:
        return "dialogExportTitle";
    default:
        return "errImportFailed";
    }
}

void mano_recording_manager_update_details(
    const mano_recording_info_t *entry, mano_recording_manager_state_t *state) {
    const char *wanted =
        entry == NULL || entry->directory == NULL ? "" : entry->directory;

    const size_t wanted_size = strlen(wanted);

    if (state->details_phase == MANO_RECORDING_DETAILS_PHASE_OUT &&
        mano_fade_settled(&state->details_fade)) {
        (void)mano_recording_set_owned(&state->details_directory, wanted,
                                       wanted_size);

        state->details_phase = wanted_size == 0U
                                   ? MANO_RECORDING_DETAILS_PHASE_NONE
                                   : MANO_RECORDING_DETAILS_PHASE_IN;

        mano_fade_sync(&state->details_fade, wanted_size != 0U);

        state->details_fade.speed =
            1.0F / MANO_RECORDING_DETAIL_FADE_IN_SECONDS;
    } else if (strcmp(wanted, state->details_directory == NULL
                                  ? ""
                                  : state->details_directory) != 0) {
        if (!mano_fade_visible(&state->details_fade)) {
            (void)mano_recording_set_owned(&state->details_directory, wanted,
                                           wanted_size);

            state->details_phase = wanted_size == 0U
                                       ? MANO_RECORDING_DETAILS_PHASE_NONE
                                       : MANO_RECORDING_DETAILS_PHASE_IN;

            mano_fade_sync(&state->details_fade, wanted_size != 0U);

            state->details_fade.speed =
                1.0F / MANO_RECORDING_DETAIL_FADE_IN_SECONDS;
        } else {
            state->details_phase = MANO_RECORDING_DETAILS_PHASE_OUT;
            mano_fade_sync(&state->details_fade, false);

            state->details_fade.speed =
                1.0F / MANO_RECORDING_DETAIL_FADE_OUT_SECONDS;
        }
    } else if (state->details_phase == MANO_RECORDING_DETAILS_PHASE_OUT) {
        state->details_phase = MANO_RECORDING_DETAILS_PHASE_IN;
        mano_fade_sync(&state->details_fade, true);

        state->details_fade.speed =
            1.0F / MANO_RECORDING_DETAIL_FADE_IN_SECONDS;
    }

    if (state->details_phase == MANO_RECORDING_DETAILS_PHASE_IN &&
        mano_fade_settled(&state->details_fade)) {
        state->details_phase = MANO_RECORDING_DETAILS_PHASE_NONE;
    }
}

void mano_recording_manager_report_result(
    mano_game_t *game, mano_recording_manager_state_t *state) {
    const mano_recording_flow_t *flow = mano_game_recordings(game);

    mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    if (library == NULL) {
        return;
    }

    const mano_library_result_t result = mano_library_take_result(library);

    if (!result.ready) {
        return;
    }

    if (!result.ok) {
        const char *title_key =
            mano_recording_error_title(state->pending_action);

        const char *title = mano_locale_tr(mano_locale_instance(), title_key,
                                           strlen(title_key));

        mano_error_report_show(
            game, title, title == NULL ? 0U : strlen(title), result.message,
            result.message == NULL ? 0U : strlen(result.message));
    }

    mano_library_result_destroy((mano_library_result_t *)&result);
    state->pending_action = MANO_RECORDING_MANAGER_ACTION_NONE;
}

void mano_recording_manager_sync_details_thumbnail(
    mano_game_t *game, const mano_recording_info_list_t *entries,
    mano_recording_manager_state_t *state) {
    const mano_recording_info_t *shown = NULL;

    for (size_t i = 0U; i < entries->count; ++i) {
        const char *directory = entries->items[i].directory;

        if (directory != NULL && state->details_directory != NULL &&
            strcmp(directory, state->details_directory) == 0) {
            shown = &entries->items[i];
            break;
        }
    }

    const mano_text_result_t wanted =
        mano_recording_manager_thumbnail_path(shown);

    const char *wanted_text =
        wanted.status == MANO_OK && wanted.text != NULL ? wanted.text : "";

    if (strcmp(state->thumbnail_path_shown == NULL
                   ? ""
                   : state->thumbnail_path_shown,
               wanted_text) != 0) {
        (void)mano_recording_set_owned(&state->thumbnail_path_shown,
                                       wanted_text, strlen(wanted_text));

        mano_fade_reset(&state->thumbnail_fade);

        if (wanted_text[0] != '\0') {
            mano_asset_cache_t *assets = mano_game_assets(game);

            if (assets != NULL) {
                mano_asset_cache_prefetch(assets, wanted_text,
                                          strlen(wanted_text));
            }
        }
    }

    free(wanted.text);

    mano_asset_cache_t *assets = mano_game_assets(game);

    if (wanted_text[0] == '\0' ||
        (assets != NULL &&
         mano_asset_cache_settled(assets, wanted_text, strlen(wanted_text)))) {
        mano_fade_sync(&state->thumbnail_fade, true);
    }
}
