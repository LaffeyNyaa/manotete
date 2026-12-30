#include "manotete/game/ui/recording_manager.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/recording_manager_dialogs.h"
#include "manotete/game/ui/recording_manager_flow.h"
#include "manotete/game/ui/recording_manager_info.h"
#include "manotete/game/ui/recording_manager_list.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

void mano_recording_manager_state_init(mano_recording_manager_state_t *state) {
    memset(state, 0, sizeof(*state));
    state->rename_modal = (mano_fade_t){.speed = 8.0F};
    state->delete_modal = (mano_fade_t){.speed = 8.0F};

    state->details_fade =
        (mano_fade_t){.speed = 1.0F / MANO_RECORDING_DETAIL_FADE_IN_SECONDS};

    state->thumbnail_fade =
        (mano_fade_t){.speed = 1.0F / MANO_RECORDING_DETAIL_FADE_IN_SECONDS};

    state->reveal_selection = true;
}

void mano_recording_manager_state_destroy(
    mano_recording_manager_state_t *state) {
    if (state == NULL) {
        return;
    }

    free(state->shown_directory);
    free(state->details_directory);
    free(state->thumbnail_path_shown);
    state->shown_directory = NULL;
    state->details_directory = NULL;
    state->thumbnail_path_shown = NULL;
}

void mano_lobby_host_enter_recording_manager(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_recording_manager_state_t **slot = mano_game_recording_view_slot(game);

    if (*slot != NULL) {
        mano_recording_manager_state_destroy(*slot);
        free(*slot);
    }

    *slot = calloc(1U, sizeof(**slot));

    if (*slot != NULL) {
        mano_recording_manager_state_init(*slot);
    }

    *mano_game_return_menu_confirm_open(game) = false;
    *mano_game_return_menu_confirm_alpha(game) = 0.0F;

    mano_library_t *library =
        mano_game_recordings(game) == NULL
            ? NULL
            : mano_recording_flow_library(mano_game_recordings(game));

    if (library != NULL) {
        mano_library_refresh(library);
    }
}

void mano_lobby_host_draw_recording_manager(const mano_lobby_host_t *host) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_recording_manager_state_t **slot = mano_game_recording_view_slot(game);

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot == NULL) {
            return;
        }

        mano_recording_manager_state_init(*slot);
    }

    mano_recording_manager_state_t *state = *slot;
    mano_recording_flow_t *flow = mano_game_recordings(game);

    mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    if (library == NULL) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            mano_surface_painter_viewport(mano_frame_surfaces(frame)),
            mano_theme_backdrop);

        const char *empty_title =
            mano_locale_tr(mano_locale_instance(), "menuRecordingManager",
                           sizeof("menuRecordingManager") - 1U);

        if (mano_screen_page_header(
                frame, empty_title,
                empty_title == NULL ? 0U : strlen(empty_title), true, 1.0F)) {
            mano_game_set_screen(game, MANO_SCREEN_MENU);
        }

        return;
    }

    mano_library_update(library);
    mano_recording_manager_report_result(game, state);

    if (mano_library_consume_changed(library)) {
        mano_lobby_host_clamp_selection(host, state);
        mano_recording_manager_reset_scroll(frame, state);
        state->reveal_selection = true;
    }

    mano_lobby_host_clamp_selection(host, state);

    const mano_recording_info_list_t *entries = mano_library_entries(library);

    const mano_recording_info_t *selected =
        state->selected < entries->count ? &entries->items[state->selected]
                                         : NULL;

    const char *selected_directory =
        selected == NULL || selected->directory == NULL ? ""
                                                        : selected->directory;

    if (strcmp(state->shown_directory == NULL ? "" : state->shown_directory,
               selected_directory) != 0) {
        free(state->shown_directory);

        state->shown_directory = mano_ui_text_duplicate(
            selected_directory, strlen(selected_directory));

        state->reveal_selection = true;

        const mano_text_result_t wanted_thumbnail =
            selected == NULL
                ? (mano_text_result_t){.status = MANO_ERR_INVALID, .text = NULL}

                : mano_recording_manager_thumbnail_path(selected);

        if (wanted_thumbnail.status == MANO_OK &&
            wanted_thumbnail.text != NULL && wanted_thumbnail.text[0] != '\0') {
            mano_asset_cache_t *assets = mano_game_assets(game);

            if (assets != NULL) {
                mano_asset_cache_prefetch(assets, wanted_thumbnail.text,
                                          strlen(wanted_thumbnail.text));
            }
        }

        free(wanted_thumbnail.text);
    }

    mano_recording_manager_sync_details_thumbnail(game, entries, state);

    mano_screen_advance_fade(frame, &state->thumbnail_fade);
    mano_screen_advance_fade(frame, &state->details_fade);
    mano_recording_manager_update_details(selected, state);

    const bool modal_active = state->rename_open || state->delete_open ||
                              mano_fade_alive(&state->rename_modal) ||
                              mano_fade_alive(&state->delete_modal);

    if (modal_active && mano_screen_consume_escape(frame)) {
        state->rename_open = false;
        mano_fade_sync(&state->rename_modal, false);
        state->delete_open = false;
        mano_fade_sync(&state->delete_modal, false);
        mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
    }

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_surface_painter_viewport(mano_frame_surfaces(frame)),
        mano_theme_backdrop);

    mano_input_block_t *guard =
        modal_active ? mano_input_block_create(frame) : NULL;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "menuRecordingManager",
                       sizeof("menuRecordingManager") - 1U);

    if (mano_screen_page_header(
            frame, title, title == NULL ? 0U : strlen(title), true, 1.0F)) {
        mano_game_set_screen(game, MANO_SCREEN_MENU);
    }

    const mano_column_boxes_t boxes = mano_recording_column_layout(frame);
    mano_lobby_host_draw_list_column(host, frame, state, &boxes);
    mano_lobby_host_draw_details_column(host, frame, state, &boxes);

    mano_input_block_destroy(guard);

    if (state->rename_open || mano_fade_alive(&state->rename_modal)) {
        mano_lobby_host_draw_rename_dialog(host, frame, state);
    }

    if (state->delete_open || mano_fade_alive(&state->delete_modal)) {
        mano_lobby_host_draw_delete_dialog(host, frame, state);
    }

    mano_screen_advance_fade(frame, &state->rename_modal);
    mano_screen_advance_fade(frame, &state->delete_modal);
}
