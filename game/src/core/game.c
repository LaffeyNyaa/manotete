#include "manotete/game/core/game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game_core.h"
#include "manotete/game/core/game_state.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/store.h"
#include "manotete/game/editor/import_flow.h"
#include "manotete/game/editor/pending_deletion.h"
#include "manotete/game/ui/about.h"
#include "manotete/game/ui/state_join.h"

#define MANO_SETTINGS_FILE_NAME "settings.json"
#define MANO_DEFAULT_VERSION ""

mano_game_t *mano_game_create(void) {
    struct mano_game *game = calloc(1U, sizeof(*game));

    if (game == NULL) {
        return NULL;
    }

    game->hooks.user = game;
    game->screens = mano_screen_router_create(&game->hooks);
    game->dialogs = mano_dialog_host_create(&game->hooks);
    game->packages = mano_package_flow_create(&game->hooks, NULL);
    game->backdrop = mano_menu_backdrop_create(&game->hooks, game->screens);
    game->recordings = mano_recording_flow_create(&game->hooks, NULL);
    game->lobby = mano_lobby_form_create();
    game->about = calloc(1U, sizeof(*game->about));

    if (game->screens == NULL || game->dialogs == NULL ||
        game->packages == NULL || game->backdrop == NULL ||
        game->recordings == NULL || game->lobby == NULL ||
        game->about == NULL) {
        mano_game_destroy(game);
        return NULL;
    }

    mano_settings_init(&game->settings);
    mano_about_state_init(game->about);
    mano_character_editor_state_init(&game->character_editor);
    mano_map_editor_state_init(&game->map_editor);
    mano_script_editor_state_init(&game->script_editor);
    game->github_icon = MANO_TEXTURE_NONE;
    game->delete_type = MANO_DELETE_KIND_NONE;

    mano_game_set_owned_text(&game->version, MANO_DEFAULT_VERSION,
                             sizeof(MANO_DEFAULT_VERSION) - 1U);

    return game;
}

void mano_game_destroy(mano_game_t *game) {
    struct mano_game *impl = game;

    if (impl == NULL) {
        return;
    }

    mano_game_core_shutdown(game);
    mano_character_editor_state_destroy(&impl->character_editor);
    mano_map_editor_state_destroy(&impl->map_editor);
    mano_settings_destroy(&impl->settings);

    if (impl->about != NULL) {
        mano_about_state_destroy(impl->about);
        free(impl->about);
    }

    mano_store_destroy(impl->data);
    mano_lobby_form_destroy(impl->lobby);
    mano_recording_flow_destroy(impl->recordings);
    mano_menu_backdrop_destroy(impl->backdrop);
    mano_package_flow_destroy(impl->packages);
    mano_dialog_host_destroy(impl->dialogs);
    mano_screen_router_destroy(impl->screens);
    mano_role_select_state_destroy(impl->role_view);
    free(impl->role_view);
    free(impl->version);
    free(impl->settings_path);
    free(impl);
}

bool mano_game_configure(mano_game_t *game, const mano_game_config_t *source) {
    if (!mano_game_core_configure_runtime(game, source)) {
        return false;
    }

    if (!mano_game_core_setup_saved_state(game)) {
        return false;
    }

    if (!mano_game_core_start_services(game, source)) {
        return false;
    }

    mano_game_core_apply_window_mode(game);
    return true;
}

void mano_game_handle_event(mano_game_t *game, const SDL_Event *event) {
    mano_game_core_handle_event(game, event);
}

void mano_game_update(mano_game_t *game, const mano_app_frame_t *window) {
    mano_game_core_update(game, window);
}

void mano_game_draw(mano_game_t *game, const mano_app_frame_t *frame) {
    mano_game_core_draw(game, frame);
}

void mano_game_set_screen(mano_game_t *game, mano_screen_t screen) {
    if (game != NULL) {
        mano_screen_router_set_screen(game->screens, screen);
    }
}

mano_screen_t mano_game_current_screen(const mano_game_t *game) {
    return game == NULL ? MANO_SCREEN_MENU
                        : mano_screen_router_current_screen(game->screens);
}

void mano_game_dispatch_screen(mano_game_t *game) {
    if (game != NULL) {
        mano_screen_router_dispatch(game->screens);
    }
}

void mano_game_update_transition(mano_game_t *game) {
    if (game != NULL && game->ui != NULL) {
        mano_screen_router_update_transition(
            game->screens, mano_frame_metrics_dt(mano_frame_metrics_of_const(
                               mano_context_frame(game->ui))));
    }
}

void mano_game_release_pending_assets(mano_game_t *game) {
    if (game != NULL) {
        mano_screen_router_release_pending_assets(game->screens);
    }
}

void mano_game_stop_music(mano_game_t *game) {
    if (game != NULL && game->music != NULL && game->audio != NULL) {
        // The music director is owned by the play subsystem; the hook lets it
        // stop its current track through the shared audio device.
        if (game->hooks.on_session_leave != NULL) {
            game->hooks.on_session_leave(
                game->hooks.user, MANO_SCREEN_PLAY_STATE, MANO_SCREEN_MENU);
        }
    }
}

void mano_game_save_settings(mano_game_t *game) {
    if (game == NULL || game->data == NULL) {
        return;
    }

    const mano_character_list_t *characters = mano_store_characters(game->data);

    mano_lobby_form_store_to_settings(
        game->lobby, &game->settings,
        characters == NULL ? NULL : characters->items,
        characters == NULL ? 0U : characters->count, game->nickname_buffer,
        strlen(game->nickname_buffer));

    mano_settings_save(&game->settings, game->settings_path);
}

bool mano_game_load_settings_and_store(mano_game_t *game) {
    mano_text_result_t user_dir;
    mano_text_result_t settings_path;
    const mano_startup_renames_t *renames;
    size_t index;
    bool renamed = false;

    if (game == NULL) {
        return false;
    }

    user_dir = mano_paths_pref_directory();

    if (user_dir.status != MANO_OK) {
        return false;
    }

    mano_store_destroy(game->data);
    game->data = NULL;

    if (mano_store_create(user_dir.text, strlen(user_dir.text), &game->data) !=
        MANO_OK) {
        free(user_dir.text);
        return false;
    }

    settings_path = mano_file_join(user_dir.text, strlen(user_dir.text),
                                   MANO_SETTINGS_FILE_NAME,
                                   sizeof(MANO_SETTINGS_FILE_NAME) - 1U);

    free(user_dir.text);

    if (settings_path.status != MANO_OK) {
        return false;
    }

    free(game->settings_path);
    game->settings_path = settings_path.text;
    (void)mano_settings_defaults(&game->settings);
    (void)mano_settings_load(&game->settings, game->settings_path);

    if (game->settings.language != NULL) {
        const char *active;

        mano_locale_set_language(mano_locale_instance(),
                                 game->settings.language,
                                 strlen(game->settings.language));

        active = mano_locale_language(mano_locale_instance());

        (void)mano_settings_set_text(&game->settings.language, active,
                                     active == NULL ? 0U : strlen(active));
    }

    renames = mano_store_load_renames(game->data);

    if (renames != NULL) {
        for (index = 0U; index < renames->characters.count; ++index) {
            const mano_id_pair_t *pair = &renames->characters.items[index];

            if (mano_lobby_form_remap_lobby_character(
                    game->lobby, pair->from,
                    pair->from == NULL ? 0U : strlen(pair->from), pair->to,
                    pair->to == NULL ? 0U : strlen(pair->to),
                    &game->settings)) {
                renamed = true;
            }
        }
    }

    return renamed;
}

void mano_game_load_user_data(mano_game_t *game) {
    if (mano_game_load_settings_and_store(game)) {
        mano_settings_save(&game->settings, game->settings_path);
    }
}

bool mano_game_remap_lobby_character(mano_game_t *game, const char *old_id,
                                     size_t old_id_size, const char *new_id,
                                     size_t new_id_size) {
    if (game == NULL) {
        return false;
    }

    return mano_lobby_form_remap_lobby_character(
        game->lobby, old_id, old_id_size, new_id, new_id_size, &game->settings);
}

void mano_game_apply_title(mano_game_t *game) {
    const char *title;

    if (game == NULL || game->app == NULL) {
        return;
    }

    title = mano_locale_tr(mano_locale_instance(), "gameTitle",
                           sizeof("gameTitle") - 1U);

    if (title != NULL) {
        SDL_SetWindowTitle(mano_app_window(game->app), title);
    }
}

void mano_game_apply_display_mode(mano_game_t *game, int display_mode) {
    bool fullscreen = display_mode == 0;

    if (game == NULL || fullscreen == game->fullscreen) {
        return;
    }

    game->fullscreen = fullscreen;

    if (game->app != NULL) {
        SDL_SetWindowFullscreen(mano_app_window(game->app),
                                fullscreen ? SDL_WINDOW_FULLSCREEN : 0U);
    }
}

mano_text_result_t mano_game_absolute_path(const mano_game_t *game,
                                           const char *relative) {
    if (game == NULL || game->data == NULL || relative == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return mano_store_path(game->data, relative, strlen(relative));
}

void mano_game_forget_texture(const mano_game_t *game, const char *relative) {
    if (game != NULL && game->assets != NULL && relative != NULL) {
        mano_asset_cache_drop(game->assets, relative, strlen(relative));
    }
}

mano_texture_id_t mano_game_resolve_texture(const mano_game_t *game,
                                            const char *relative) {
    if (game == NULL || game->assets == NULL || relative == NULL) {
        return MANO_TEXTURE_NONE;
    }

    return mano_asset_cache_texture(game->assets, relative, strlen(relative));
}

void mano_game_show_error(mano_game_t *game, const char *title,
                          size_t title_size, const char *message,
                          size_t message_size) {
    if (game != NULL) {
        mano_dialog_host_show_error(game->dialogs, title, title_size, message,
                                    message_size);
    }
}

void mano_game_clear_departed_screen_dialogs(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    game->return_menu_confirm_open = false;
    game->return_menu_confirm_alpha = 0.0F;
    game->delete_confirm_open = false;
    game->delete_type = MANO_DELETE_KIND_NONE;
    game->delete_index = 0U;

    if (mano_package_flow_active_modal(game->packages) ==
            MANO_PACKAGE_MODAL_MESSAGE ||
        mano_package_flow_active_modal(game->packages) ==
            MANO_PACKAGE_MODAL_IMPORT) {
        mano_package_flow_close_modal(game->packages);
    }

    if (mano_package_flow_active_modal(game->packages) ==
        MANO_PACKAGE_MODAL_NONE) {
        mano_game_set_owned_text(mano_package_flow_message(game->packages),
                                 NULL, 0U);

        mano_game_set_owned_text(
            mano_package_flow_overwrite_text(game->packages), NULL, 0U);
    }

    if (game->hooks.clear_departed_dialogs != NULL) {
        game->hooks.clear_departed_dialogs(game->hooks.user);
    }
}

void mano_game_begin_session_recording(mano_game_t *game) {
    if (game != NULL) {
        mano_recording_flow_begin_session_recording(game->recordings);
    }
}

void mano_game_end_session_recording(mano_game_t *game) {
    if (game != NULL) {
        mano_recording_flow_end_session_recording(game->recordings);
    }
}

void mano_game_start_recording_playback(mano_game_t *game,
                                        const char *directory) {
    if (game != NULL && directory != NULL) {
        mano_recording_flow_start_playback(game->recordings, directory,
                                           strlen(directory));
        mano_game_set_screen(game, MANO_SCREEN_REPLAY);
    }
}

void mano_game_stop_recording_playback(mano_game_t *game) {
    if (game != NULL) {
        mano_recording_flow_stop_playback(game->recordings);
    }
}

void mano_game_request_replay_seek(mano_game_t *game, double seconds) {
    if (game != NULL) {
        mano_recording_flow_request_seek(game->recordings, seconds);
    }
}

void mano_game_request_replay_pause_toggle(mano_game_t *game) {
    if (game != NULL) {
        mano_recording_flow_toggle_pause(game->recordings);
    }
}

void mano_game_update_recording_flow(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    mano_recording_flow_update(game->recordings);

    // A playback that failed has already reported its error; leave the replay
    // screen so the manager can show the list again instead of a blank play
    // view.
    if (mano_game_current_screen(game) == MANO_SCREEN_REPLAY &&
        mano_recording_flow_play_failed(game->recordings)) {
        mano_game_stop_recording_playback(game);
        mano_game_set_screen(game, MANO_SCREEN_RECORDING_MANAGER);
    }

    mano_menu_backdrop_update_cleanup(game->backdrop);

    mano_menu_backdrop_update(
        game->backdrop, game->ui == NULL
                            ? 0.0F
                            : mano_frame_metrics_dt(mano_frame_metrics_of_const(
                                  mano_context_frame(game->ui))));
}

bool mano_game_play_screen_active(const mano_game_t *game) {
    const mano_screen_t current = mano_game_current_screen(game);
    return current == MANO_SCREEN_PLAY_STATE || current == MANO_SCREEN_REPLAY;
}

void mano_game_refresh_menu_background(mano_game_t *game) {
    if (game != NULL) {
        mano_menu_backdrop_refresh(game->backdrop);
    }
}

void mano_game_update_menu_background(mano_game_t *game) {
    if (game != NULL) {
        mano_menu_backdrop_update(
            game->backdrop,
            game->ui == NULL
                ? 0.0F
                : mano_frame_metrics_dt(mano_frame_metrics_of_const(
                      mano_context_frame(game->ui))));
    }
}

void mano_game_stop_menu_background(mano_game_t *game) {
    if (game != NULL) {
        mano_menu_backdrop_stop(game->backdrop);
    }
}

void mano_game_draw_menu_background(mano_game_t *game) {
    if (game != NULL) {
        mano_menu_backdrop_draw(game->backdrop);
    }
}

void mano_game_close_served_room(mano_game_t *game, const char *reason_key) {
    if (game != NULL && game->hooks.close_served_room != NULL) {
        game->hooks.close_served_room(game->hooks.user, reason_key);
    }
}

void mano_game_start_import(mano_game_t *game, mano_dialog_kind_t kind,
                            const char *path, size_t path_size) {
    if (game != NULL) {
        mano_import_flow_dispatch_start(game, kind, path, path_size);
    }
}

void mano_game_poll_import(mano_game_t *game) {
    if (game != NULL) {
        mano_import_flow_dispatch_poll(game);
    }
}

void mano_game_execute_delete(mano_game_t *game) {
    if (game != NULL) {
        mano_pending_deletion_run(game);
    }
}

void mano_game_set_text_field(char *out, size_t capacity, const char *text,
                              size_t size) {
    mano_game_set_transient_text(out, capacity, text, size);
}

bool mano_game_remembered_floor_index(const float *floors, size_t floor_count,
                                      bool has_remembered, float remembered,
                                      size_t *out_index) {
    int level;
    size_t index;

    if (out_index == NULL || floors == NULL || floor_count == 0U) {
        return false;
    }

    if (has_remembered) {
        level = (int)lroundf(remembered / MANO_FLOOR_HEIGHT);

        for (index = 0U; index < floor_count; ++index) {
            if ((int)lroundf(floors[index] / MANO_FLOOR_HEIGHT) == level) {
                *out_index = index;
                return true;
            }
        }
    }

    *out_index = 0U;
    return true;
}
