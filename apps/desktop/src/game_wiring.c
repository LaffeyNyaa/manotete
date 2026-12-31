#include "manotete/apps/game_wiring.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/context.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/recording/recorder_ops.h"
#include "manotete/game/recording/recording_text_types.h"
#include "manotete/game/ui/card_list_page.h"
#include "manotete/game/ui/card_lists.h"
#include "manotete/game/ui/character_edit.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/map_edit.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/overlay.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/scene_edit_host.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

#include "manotete/apps/game_wiring_state.h"

mano_game_wiring_t *mano_game_wiring_of(void *user) {
    return (mano_game_wiring_t *)user;
}

static void hook_on_dialog_job(void *user, mano_dialog_kind_t kind,
                               const char *path, size_t path_size) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_game_start_import(wiring->game, kind, path, path_size);
}

static void hook_on_error(void *user, const char *title, size_t title_size,
                          const char *message, size_t message_size) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    mano_screen_host_show_error(wiring->screens_ui, title, title_size, message,
                                message_size);
}

static void hook_clear_departed_dialogs(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_overlay_state_t *overlays = wiring->overlays;

    if (overlays != NULL) {
        overlays->busy_open = false;
        overlays->busy_exporting = false;
    }
}

static void draw_card_list(mano_game_wiring_t *wiring, bool characters) {
    mano_card_list_page_t **slot = mano_game_editor_view_slot(wiring->game);

    if (slot == NULL) {
        return;
    }

    if (*slot == NULL) {
        *slot = mano_card_list_page_create();
    }

    if (characters) {
        mano_card_lists_draw_character_list(wiring->game, *slot);
    } else {
        mano_card_lists_draw_map_list(wiring->game, *slot);
    }
}

static void hook_draw_screen(void *user, mano_screen_t screen) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_game_t *game = wiring->game;

    switch (screen) {
    case MANO_SCREEN_MENU:
        mano_screen_host_draw_menu(wiring->screens_ui);
        break;
    case MANO_SCREEN_SETTINGS:
        mano_screen_host_draw_settings(wiring->screens_ui);
        break;
    case MANO_SCREEN_ABOUT:
        mano_screen_host_draw_about(wiring->screens_ui);
        break;
    case MANO_SCREEN_CHARACTER_LIST:
        draw_card_list(wiring, true);
        break;
    case MANO_SCREEN_CHARACTER_EDIT:
        mano_character_edit_host_draw(game);
        break;
    case MANO_SCREEN_MAP_LIST:
        draw_card_list(wiring, false);
        break;
    case MANO_SCREEN_MAP_EDIT:
        mano_map_edit_host_draw(game);
        break;
    case MANO_SCREEN_SCENE_EDIT:
        mano_scene_edit_host_draw(game);
        break;
    case MANO_SCREEN_SCRIPT_LIST:
        mano_script_editor_host_draw_script_list(wiring->script_ui);
        break;
    case MANO_SCREEN_SCRIPT_EDIT:
        mano_script_editor_host_draw_script_edit(wiring->script_ui);
        break;
    case MANO_SCREEN_NEW_GAME:
        mano_lobby_host_draw_new(wiring->lobby_ui);
        break;
    case MANO_SCREEN_JOIN_GAME:
        mano_lobby_host_draw_join(wiring->lobby_ui);
        break;
    case MANO_SCREEN_ROLE_SELECT:
        mano_lobby_host_draw_role_select(wiring->lobby_ui);
        break;
    case MANO_SCREEN_LOADING:
        mano_lobby_host_draw_loading(wiring->lobby_ui);
        break;
    case MANO_SCREEN_PLAY_STATE:
        if (mano_game_play_screen_active(game)) {
            if (mano_recording_flow_play_loading(mano_game_recordings(game))) {
                mano_play_view_draw_play_loading(
                    mano_context_frame(mano_game_ui(game)));
            } else if (mano_game_active_play_room_const(game) != NULL) {
                mano_play_view_t **slot = mano_game_play_view_slot(game);

                if (*slot == NULL) {
                    *slot = mano_play_view_create();
                    wiring->play_view = *slot;
                }

                if (*slot != NULL) {
                    mano_play_view_draw(*slot, game);
                }
            }
        }

        break;
    case MANO_SCREEN_RECORDING_MANAGER:
        mano_lobby_host_draw_recording_manager(wiring->lobby_ui);
        break;
    case MANO_SCREEN_REPLAY:
        if (mano_game_active_play_room_const(game) != NULL) {
            mano_play_view_t **slot = mano_game_play_view_slot(game);

            if (*slot == NULL) {
                *slot = mano_play_view_create();
                wiring->play_view = *slot;
            }

            if (*slot != NULL) {
                mano_play_view_draw(*slot, game);
            }
        }

        break;
    default:
        break;
    }
}

static void hook_draw_overlays(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_screen_host_draw_overlays(wiring->screens_ui);
    mano_screen_host_pump_file_failures(wiring->screens_ui);
}

static bool hook_overlay_blocking(void *user) {
    return mano_overlay_blocking(mano_game_wiring_of(user)->game);
}

static void hook_release_screen_assets(void *user, mano_screen_t from) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_screen_host_release_screen_assets(wiring->screens_ui, from);
}

static void hook_clear_assets(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_asset_cache_clear(mano_game_assets(wiring->game));
}

static bool hook_screen_paths_ready(void *user, const mano_text_list_t *paths) {
    return mano_screen_host_paths_ready(mano_game_wiring_of(user)->screens_ui,
                                        paths);
}

static void hook_on_screen_enter(void *user, mano_screen_t screen,
                                 mano_screen_t from) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    (void)from;

    if (screen == MANO_SCREEN_RECORDING_MANAGER) {
        mano_lobby_host_enter_recording_manager(wiring->lobby_ui);
    }

    if (screen == MANO_SCREEN_NEW_GAME) {
        mano_lobby_host_prune_missing_roles(wiring->lobby_ui);
    }
}

static void hook_on_screen_leave(void *user, mano_screen_t screen,
                                 mano_screen_t to) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    (void)to;

    if (screen == MANO_SCREEN_SCRIPT_EDIT) {
        mano_script_work_host_cancel(wiring->script_work_ui);
    }

    if (screen == MANO_SCREEN_NEW_GAME) {
        mano_lobby_host_cancel_role_modal(wiring->lobby_ui);
    }
}

static void hook_on_session_leave(void *user, mano_screen_t from,
                                  mano_screen_t to) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    (void)from;
    (void)to;

    if (wiring->net_driver != NULL) {
        mano_play_net_driver_destroy(wiring->net_driver);
        wiring->net_driver = NULL;
    }

    wiring->active_room = NULL;
    wiring->active_driver = NULL;

    // Stops session music, closes the room with a reason and releases the
    // session and its play view.
    mano_game_leave_session_screen(wiring->game);
    wiring->play_view = NULL;
}

static void hook_stop_menu_background(void *user) {
    mano_game_stop_menu_background(mano_game_wiring_of(user)->game);
}

static void hook_refresh_menu_background(void *user) {
    mano_game_refresh_menu_background(mano_game_wiring_of(user)->game);
}

static void *hook_library_create(void *user, const char *root,
                                 size_t root_size) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    wiring->library =
        mano_library_create(root, root_size, mano_game_tasks(wiring->game));

    return wiring->library;
}

static void hook_library_destroy(void *user, void *library) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->library == library) {
        wiring->library = NULL;
    }

    mano_library_destroy(library);
}

static void hook_recover_recordings(void *user, const char *root,
                                    size_t root_size) {
    (void)user;
    mano_recorder_ops_recover_recordings(root, root_size);
}

static bool hook_library_busy(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    return wiring->library != NULL && mano_library_busy(wiring->library);
}

static bool hook_recorder_active(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    return wiring->recorder != NULL;
}

static void hook_library_refresh(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->library != NULL) {
        mano_library_refresh(wiring->library);
    }
}

static void hook_library_update(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->library != NULL) {
        mano_library_update(wiring->library);
    }
}

static void hook_library_entries(void *user,
                                 mano_game_recording_visitor_t visitor,
                                 void *visitor_user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->library == NULL || visitor == NULL) {
        return;
    }

    const mano_recording_info_list_t *list =
        mano_library_entries(wiring->library);

    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        const mano_recording_info_t *entry = &list->items[index];
        const char *directory = entry->directory;

        visitor(directory, directory != NULL ? strlen(directory) : 0U,
                entry->playable, visitor_user);
    }
}

static void *hook_menu_background_create(void *user, const char *directory,
                                         size_t directory_size) {
    return mano_menu_background_create(mano_game_wiring_of(user)->game,
                                       directory, directory_size);
}

static void hook_menu_background_destroy(void *user, void *background) {
    (void)user;
    mano_menu_background_destroy(background);
}

static void hook_menu_background_update(void *user, void *background,
                                        bool *ready, bool *failed,
                                        bool *ended) {
    (void)user;
    mano_menu_background_update(background);
    *ready = mano_menu_background_ready(background);
    *failed = mano_menu_background_failed(background);
    *ended = mano_menu_background_ended(background);
}

static void hook_menu_background_draw(void *user, void *background) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    mano_menu_background_draw(background,
                              mano_context_frame(mano_game_ui(wiring->game)));
}

static void hook_reset_play(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->net_driver != NULL) {
        mano_play_net_driver_destroy(wiring->net_driver);
        wiring->net_driver = NULL;
    }

    wiring->active_room = NULL;
    wiring->active_driver = NULL;
    mano_game_set_active_play(wiring->game, NULL, NULL);
}

static void hook_set_active_play(void *user, void *room, void *driver) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    wiring->active_room = room;
    wiring->active_driver = driver;
    mano_game_set_active_play(wiring->game, room, driver);
}

static void hook_begin_session_recording(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->recorder != NULL) {
        return;
    }

    mano_session_t *session = mano_game_session(wiring->game);

    if (session == NULL) {
        return;
    }

    wiring->recorder = mano_recorder_create(wiring->game, session);

    if (wiring->recorder != NULL) {
        mano_recording_flow_set_recorder(mano_game_recordings(wiring->game),
                                         wiring->recorder);
    }
}

static void hook_end_session_recording(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->recorder != NULL) {
        // The flow keeps the recorder until a later update reports it done,
        // so only finishing here leaves no dangling handle behind.
        mano_recorder_finish(wiring->recorder);
    }
}

static void hook_recorder_update(void *user, void *recorder, bool *finished,
                                 char **directory) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_recorder_t *active = recorder;

    mano_recorder_update(active);
    *finished = mano_recorder_finished(active);

    const char *path = mano_recorder_directory(active);
    const size_t size = path != NULL ? strlen(path) : 0U;
    char *copy = malloc(size + 1U);

    if (copy != NULL) {
        if (size > 0U) {
            memcpy(copy, path, size);
        }

        copy[size] = '\0';
    }

    *directory = copy;

    if (*finished) {
        if (wiring->recorder == active) {
            wiring->recorder = NULL;
        }

        mano_recorder_destroy(active);

        if (wiring->library != NULL) {
            mano_library_refresh(wiring->library);
        }
    }
}

static void hook_library_prune_short(void *user,
                                     const mano_text_list_t *paths) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->library == NULL) {
        return;
    }

    // Both text list types share the same POD layout: {items, count, capacity}.
    mano_library_prune_short(wiring->library,
                             (const mano_recording_text_list_t *)paths);
}

static void *hook_playback_create(void *user, const char *directory,
                                  size_t directory_size) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    wiring->playback =
        mano_playback_create(wiring->game, directory, directory_size);

    // Only the replay screen enters through this hook, so the menu backdrop
    // playback keeps its own immediate start without the reveal gate.
    mano_playback_set_reveal(wiring->playback, true);

    return wiring->playback;
}

static void hook_playback_destroy(void *user, void *playback) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    if (wiring->playback == playback) {
        wiring->playback = NULL;
    }

    mano_playback_destroy(playback);
}

static void hook_playback_seek(void *user, void *playback, double seconds) {
    (void)user;
    mano_playback_seek(playback, seconds);
}

static void hook_playback_toggle_pause(void *user, void *playback) {
    (void)user;
    mano_playback_toggle_paused(playback);
}

static void hook_playback_update(void *user, void *playback, double *position,
                                 double *duration, bool *loading, bool *failed,
                                 bool *paused, bool *seeking, char **error) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_playback_update(playback);
    *position = mano_playback_position(playback);
    *duration = mano_playback_duration(playback);
    *loading = mano_playback_state(playback) == MANO_PLAYBACK_LOADING;
    *failed = mano_playback_state(playback) == MANO_PLAYBACK_FAILED;
    *paused = mano_playback_paused(playback);
    *seeking = mano_playback_busy(playback);

    if (*failed) {
        const char *text = mano_playback_error(playback);
        const size_t size = text != NULL ? strlen(text) : 0U;
        char *copy = malloc(size + 1U);

        if (copy != NULL) {
            if (size > 0U) {
                memcpy(copy, text, size);
            }

            copy[size] = '\0';
        }

        *error = copy;
    }

    if (*loading || *failed) {
        return;
    }

    mano_play_room_t *room = mano_playback_room(playback);

    if (room != NULL && wiring->active_room != room) {
        hook_set_active_play(wiring, room, NULL);
    }
}

static void hook_prune_recordings(void *user, const char *root,
                                  const char *keep_directory) {
    (void)user;

    mano_prune_recordings(root, root != NULL ? strlen(root) : 0U,
                          keep_directory,
                          keep_directory != NULL ? strlen(keep_directory) : 0U);
}

static const char *hook_playback_directory(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);

    return wiring->playback != NULL ? mano_playback_directory(wiring->playback)
                                    : NULL;
}

static void hook_script_export_update(void *user) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_script_work_host_export_update(wiring->script_work_ui);
}

static void hook_on_script_message(void *user, const char *message,
                                   size_t message_size) {
    mano_game_wiring_t *wiring = mano_game_wiring_of(user);
    mano_script_state_t *state = mano_game_script_view(wiring->game);

    if (state != NULL) {
        mano_script_state_set_message(state, message, message_size);
    }
}

static void hook_close_served_room(void *user, const char *reason_key) {
    mano_game_close_served_room(mano_game_wiring_of(user)->game, reason_key);
}

void mano_game_wiring_update_session(mano_game_wiring_t *wiring) {
    if (wiring == NULL) {
        return;
    }

    mano_session_t *session = mano_game_session(wiring->game);

    if (session != NULL) {
        mano_session_update(session);

        // An unexpected closure reports itself and returns to the menu; the
        // leave hook releases the session once the transition commits.
        mano_game_report_session_closed(wiring->game);

        if (mano_game_play_view(wiring->game) == NULL) {
            wiring->play_view = NULL;
        }

        if (wiring->net_driver == NULL) {
            wiring->net_driver = mano_play_net_driver_create(session);
        }

        if (wiring->net_driver != NULL) {
            const mano_play_room_t *room = mano_session_room_const(session);

            const mano_play_driver_t *driver =
                mano_play_net_driver_driver(wiring->net_driver);

            if (room != NULL && wiring->active_room != room) {
                hook_set_active_play(wiring, (void *)room, (void *)driver);
            }
        }
    }
}

mano_game_wiring_t *mano_game_wiring_create(mano_game_t *game) {
    if (game == NULL) {
        return NULL;
    }

    mano_game_wiring_t *wiring = calloc(1U, sizeof(*wiring));

    if (wiring == NULL) {
        return NULL;
    }

    wiring->game = game;

    wiring->music_arbitrator = mano_play_music_arbitrator_create();

    wiring->music_director =
        mano_play_music_director_create(wiring->music_arbitrator);

    wiring->overlays = malloc(sizeof(mano_overlay_state_t));

    if (wiring->overlays != NULL) {
        mano_overlay_state_init(wiring->overlays);
    }

    wiring->screens_ui = mano_screen_host_create(game);
    wiring->editors_ui = mano_editor_host_create(game);
    wiring->script_ui = mano_script_editor_host_create(game);
    wiring->script_work_ui = mano_script_work_host_create(game);
    wiring->lobby_ui = mano_lobby_host_create(game);

    if (wiring->screens_ui == NULL || wiring->editors_ui == NULL ||
        wiring->script_ui == NULL || wiring->script_work_ui == NULL ||
        wiring->lobby_ui == NULL || wiring->overlays == NULL) {
        mano_game_wiring_destroy(wiring);
        return NULL;
    }

    *mano_game_overlays_slot(game) = wiring->overlays;
    mano_game_set_screens_ui(game, wiring->screens_ui);
    mano_game_set_editors_ui(game, wiring->editors_ui);
    mano_game_set_script_ui(game, wiring->script_ui);
    mano_game_set_script_work_ui(game, wiring->script_work_ui);
    mano_game_set_lobby_ui(game, wiring->lobby_ui);

    mano_game_set_music_arbitrator(game, wiring->music_arbitrator);
    mano_game_set_music_director(game, wiring->music_director);

    mano_game_hooks_t hooks = {
        .user = wiring,
        .on_dialog_job = hook_on_dialog_job,
        .on_error = hook_on_error,
        .clear_departed_dialogs = hook_clear_departed_dialogs,
        .draw_screen = hook_draw_screen,
        .draw_overlays = hook_draw_overlays,
        .overlay_blocking = hook_overlay_blocking,
        .release_screen_assets = hook_release_screen_assets,
        .clear_assets = hook_clear_assets,
        .screen_paths_ready = hook_screen_paths_ready,
        .on_screen_enter = hook_on_screen_enter,
        .on_screen_leave = hook_on_screen_leave,
        .on_session_leave = hook_on_session_leave,
        .stop_menu_background = hook_stop_menu_background,
        .refresh_menu_background = hook_refresh_menu_background,
        .library_create = hook_library_create,
        .library_destroy = hook_library_destroy,
        .recover_recordings = hook_recover_recordings,
        .library_busy = hook_library_busy,
        .recorder_active = hook_recorder_active,
        .library_refresh = hook_library_refresh,
        .library_update = hook_library_update,
        .library_prune_short = hook_library_prune_short,
        .library_entries = hook_library_entries,
        .menu_background_create = hook_menu_background_create,
        .menu_background_destroy = hook_menu_background_destroy,
        .menu_background_update = hook_menu_background_update,
        .menu_background_draw = hook_menu_background_draw,
        .reset_play = hook_reset_play,
        .set_active_play = hook_set_active_play,
        .begin_session_recording = hook_begin_session_recording,
        .end_session_recording = hook_end_session_recording,
        .recorder_update = hook_recorder_update,
        .playback_create = hook_playback_create,
        .playback_destroy = hook_playback_destroy,
        .playback_seek = hook_playback_seek,
        .playback_toggle_pause = hook_playback_toggle_pause,
        .playback_update = hook_playback_update,
        .prune_recordings = hook_prune_recordings,
        .playback_directory = hook_playback_directory,
        .script_export_update = hook_script_export_update,
        .on_script_message = hook_on_script_message,
        .close_served_room = hook_close_served_room,
    };

    wiring->hooks = hooks;
    mano_game_wiring_install_package_hooks(wiring);
    mano_game_set_hooks(game, &wiring->hooks);
    return wiring;
}

void mano_game_wiring_destroy(mano_game_wiring_t *wiring) {
    if (wiring == NULL) {
        return;
    }

    if (wiring->net_driver != NULL) {
        mano_play_net_driver_destroy(wiring->net_driver);
    }

    if (wiring->recorder != NULL) {
        mano_recorder_destroy(wiring->recorder);
    }

    if (wiring->play_view != NULL) {
        mano_play_view_destroy(wiring->play_view);
    }

    if (wiring->overlays != NULL) {
        mano_overlay_state_destroy(wiring->overlays);
        free(wiring->overlays);
    }

    mano_play_music_director_destroy(wiring->music_director);
    mano_play_music_arbitrator_destroy(wiring->music_arbitrator);
    mano_screen_host_destroy(wiring->screens_ui);
    mano_editor_host_destroy(wiring->editors_ui);
    mano_script_editor_host_destroy(wiring->script_ui);
    mano_script_work_host_destroy(wiring->script_work_ui);
    mano_lobby_host_destroy(wiring->lobby_ui);
    free(wiring);
}
