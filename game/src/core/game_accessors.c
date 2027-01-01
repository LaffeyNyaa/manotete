#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/game_state.h"
#include "manotete/game/data/map.h"
#include "manotete/game/ui/play_view.h"

// Core subcomponents, borrowed from `game`.
mano_screen_router_t *mano_game_screens(mano_game_t *game) {
    return game == NULL ? NULL : game->screens;
}

mano_dialog_host_t *mano_game_dialogs(mano_game_t *game) {
    return game == NULL ? NULL : game->dialogs;
}

mano_package_flow_t *mano_game_packages(mano_game_t *game) {
    return game == NULL ? NULL : game->packages;
}

mano_menu_backdrop_t *mano_game_backdrop(mano_game_t *game) {
    return game == NULL ? NULL : game->backdrop;
}

mano_recording_flow_t *mano_game_recordings(mano_game_t *game) {
    return game == NULL ? NULL : game->recordings;
}

mano_lobby_form_t *mano_game_lobby(mano_game_t *game) {
    return game == NULL ? NULL : game->lobby;
}

const mano_game_hooks_t *mano_game_hooks(const mano_game_t *game) {
    return game == NULL ? NULL : &game->hooks;
}

void mano_game_set_hooks(mano_game_t *game, const mano_game_hooks_t *hooks) {
    if (game == NULL) {
        return;
    }

    if (hooks == NULL) {
        memset(&game->hooks, 0, sizeof(game->hooks));
        game->hooks.user = game;
    } else {
        game->hooks = *hooks;
    }
}

// Engine services, borrowed from `game`.
mano_app_t *mano_game_app(const mano_game_t *game) {
    return game == NULL ? NULL : game->app;
}

mano_renderer_t *mano_game_gpu(const mano_game_t *game) {
    return game == NULL ? NULL : game->gpu;
}

mano_context_t *mano_game_ui(const mano_game_t *game) {
    return game == NULL ? NULL : game->ui;
}

mano_audio_t *mano_game_audio(const mano_game_t *game) {
    return game == NULL ? NULL : game->audio;
}

mano_asset_cache_t *mano_game_assets(const mano_game_t *game) {
    return game == NULL ? NULL : game->assets;
}

mano_store_t *mano_game_data(const mano_game_t *game) {
    return game == NULL ? NULL : game->data;
}

void mano_game_set_data(mano_game_t *game, const mano_store_t *store) {
    if (game != NULL) {
        game->data = store;
    }
}

mano_task_pool_t *mano_game_tasks(const mano_game_t *game) {
    return game == NULL ? NULL : game->tasks;
}

mano_task_pool_t *mano_game_online_tasks(const mano_game_t *game) {
    return game == NULL ? NULL : game->online_tasks;
}

mano_play_music_arbitrator_t *
mano_game_music_arbitrator(const mano_game_t *game) {
    return game == NULL ? NULL : game->music_arbitrator;
}

mano_play_music_director_t *mano_game_music(const mano_game_t *game) {
    return game == NULL ? NULL : game->music;
}

void mano_game_set_music_arbitrator(
    mano_game_t *game, const mano_play_music_arbitrator_t *arbitrator) {
    if (game != NULL) {
        game->music_arbitrator = arbitrator;
    }
}

void mano_game_set_music_director(mano_game_t *game,
                                  const mano_play_music_director_t *director) {
    if (game != NULL) {
        game->music = director;
    }
}

mano_session_t *mano_game_session(const mano_game_t *game) {
    return game == NULL ? NULL : game->session;
}

void mano_game_set_session(mano_game_t *game, mano_session_t *session) {
    if (game != NULL) {
        game->session = session;
    }
}

mano_server_browser_t *mano_game_server_browser(const mano_game_t *game) {
    return game == NULL ? NULL : game->server_browser;
}

mano_net_driver_t *mano_game_session_driver(const mano_game_t *game) {
    return game == NULL ? NULL : game->session_driver;
}

mano_import_job_t *mano_game_import_job(const mano_game_t *game) {
    return game == NULL ? NULL : game->import_job;
}

void **mano_game_import_job_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->import_job;
}

const mano_play_room_t *
mano_game_active_play_room_const(const mano_game_t *game) {
    return game == NULL ? NULL : game->active_play_room;
}

const mano_play_driver_t *
mano_game_active_play_driver_const(const mano_game_t *game) {
    return game == NULL ? NULL : game->active_play_driver;
}

void mano_game_set_active_play(mano_game_t *game, const mano_play_room_t *room,
                               const mano_play_driver_t *driver) {
    if (game != NULL) {
        game->active_play_room = room;
        game->active_play_driver = driver;
    }
}

bool mano_game_close_play_layers(mano_game_t *game) {
    return game == NULL ? false
                        : mano_play_view_close_layers(game->play_view, game);
}

// UI hosts, borrowed from `game`.
mano_screen_host_t *mano_game_screens_ui(mano_game_t *game) {
    return game == NULL ? NULL : game->screens_ui;
}

mano_editor_host_t *mano_game_editors_ui(mano_game_t *game) {
    return game == NULL ? NULL : game->editors_ui;
}

mano_script_editor_host_t *mano_game_script_ui(mano_game_t *game) {
    return game == NULL ? NULL : game->script_ui;
}

mano_script_work_host_t *mano_game_script_work_ui(mano_game_t *game) {
    return game == NULL ? NULL : game->script_work_ui;
}

mano_lobby_host_t *mano_game_lobby_ui(mano_game_t *game) {
    return game == NULL ? NULL : game->lobby_ui;
}

void mano_game_set_screens_ui(mano_game_t *game,
                              const mano_screen_host_t *host) {
    if (game != NULL) {
        game->screens_ui = host;
    }
}

void mano_game_set_editors_ui(mano_game_t *game,
                              const mano_editor_host_t *host) {
    if (game != NULL) {
        game->editors_ui = host;
    }
}

void mano_game_set_script_ui(mano_game_t *game,
                             const mano_script_editor_host_t *host) {
    if (game != NULL) {
        game->script_ui = host;
    }
}

void mano_game_set_script_work_ui(mano_game_t *game,
                                  const mano_script_work_host_t *host) {
    if (game != NULL) {
        game->script_work_ui = host;
    }
}

void mano_game_set_lobby_ui(mano_game_t *game, const mano_lobby_host_t *host) {
    if (game != NULL) {
        game->lobby_ui = host;
    }
}

// UI view states and their ownership slots.
mano_settings_state_t **mano_game_settings_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->settings_view;
}

mano_join_state_t **mano_game_join_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->join_view;
}

mano_new_game_state_t **mano_game_new_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->new_view;
}

mano_role_select_state_t **mano_game_role_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->role_view;
}

mano_card_list_page_t **mano_game_editor_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->editor_view;
}

mano_character_state_t **mano_game_character_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->character_view;
}

mano_map_state_t **mano_game_map_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->map_view;
}

mano_scene_state_t **mano_game_scene_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->scene_view;
}

mano_script_state_t **mano_game_script_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->script_view;
}

mano_play_view_t **mano_game_play_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->play_view;
}

mano_overlay_state_t **mano_game_overlays_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->overlays;
}

mano_recording_manager_state_t **
mano_game_recording_view_slot(mano_game_t *game) {
    return game == NULL ? NULL : &game->recording_view;
}

mano_settings_state_t *mano_game_settings_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->settings_view;
}

mano_join_state_t *mano_game_join_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->join_view;
}

mano_new_game_state_t *mano_game_new_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->new_view;
}

mano_role_select_state_t *mano_game_role_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->role_view;
}

mano_card_list_page_t *mano_game_editor_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->editor_view;
}

mano_character_state_t *mano_game_character_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->character_view;
}

mano_map_state_t *mano_game_map_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->map_view;
}

mano_scene_state_t *mano_game_scene_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->scene_view;
}

mano_script_state_t *mano_game_script_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->script_view;
}

void mano_game_set_script_view(mano_game_t *game,
                               const mano_script_state_t *view) {
    if (game != NULL) {
        game->script_view = view;
    }
}

mano_play_view_t *mano_game_play_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->play_view;
}

void mano_game_set_play_view(mano_game_t *game, const mano_play_view_t *view) {
    if (game != NULL) {
        game->play_view = view;
    }
}

mano_overlay_state_t *mano_game_overlays(const mano_game_t *game) {
    return game == NULL ? NULL : game->overlays;
}

mano_recording_manager_state_t *
mano_game_recording_view(const mano_game_t *game) {
    return game == NULL ? NULL : game->recording_view;
}

// Mutable editor state and per-game transient fields.
mano_character_editor_state_t *mano_game_character_editor(mano_game_t *game) {
    return game == NULL ? NULL : &game->character_editor;
}

mano_map_editor_state_t *mano_game_map_editor(mano_game_t *game) {
    return game == NULL ? NULL : &game->map_editor;
}

mano_script_editor_state_t *mano_game_script_editor(mano_game_t *game) {
    return game == NULL ? NULL : &game->script_editor;
}

const mano_script_editor_state_t *
mano_game_script_editor_const(const mano_game_t *game) {
    return game == NULL ? NULL : &game->script_editor;
}

mano_settings_t *mano_game_settings(mano_game_t *game) {
    return game == NULL ? NULL : &game->settings;
}

const mano_settings_t *mano_game_settings_const(const mano_game_t *game) {
    return game == NULL ? NULL : &game->settings;
}

const char *mano_game_settings_path(const mano_game_t *game) {
    return game == NULL ? NULL : game->settings_path;
}

const char *mano_game_version(const mano_game_t *game) {
    return game == NULL ? NULL : game->version;
}

mano_about_state_t *mano_game_about(mano_game_t *game) {
    return game == NULL ? NULL : game->about;
}

mano_character_t *mano_game_current_character(mano_game_t *game) {
    if (game == NULL || game->data == NULL) {
        return NULL;
    }

    const size_t index = game->character_editor.character_index;
    const mano_character_list_t *characters = mano_store_characters(game->data);

    return index < characters->count ? &characters->items[index] : NULL;
}

mano_map_t *mano_game_current_map(mano_game_t *game) {
    if (game == NULL || game->data == NULL) {
        return NULL;
    }

    const size_t index = game->map_editor.map_index;
    const mano_map_list_t *maps = mano_store_maps(game->data);

    return index < maps->count ? &maps->items[index] : NULL;
}

mano_scene_t *mano_game_current_scene(mano_game_t *game) {
    mano_map_t *map_data = mano_game_current_map(game);

    if (map_data == NULL) {
        return NULL;
    }

    return mano_map_scene_at(map_data, game->map_editor.scene_index);
}

char *mano_game_nickname_buffer(mano_game_t *game) {
    return game == NULL ? NULL : game->nickname_buffer;
}

size_t *mano_game_delete_index(mano_game_t *game) {
    return game == NULL ? NULL : &game->delete_index;
}

mano_delete_kind_t *mano_game_delete_type(mano_game_t *game) {
    return game == NULL ? NULL : &game->delete_type;
}

bool *mano_game_delete_confirm_open(mano_game_t *game) {
    return game == NULL ? NULL : &game->delete_confirm_open;
}

float *mano_game_return_menu_confirm_alpha(mano_game_t *game) {
    return game == NULL ? NULL : &game->return_menu_confirm_alpha;
}

bool *mano_game_return_menu_confirm_open(mano_game_t *game) {
    return game == NULL ? NULL : &game->return_menu_confirm_open;
}

float *mano_game_import_phase(mano_game_t *game) {
    return game == NULL ? NULL : &game->import_phase;
}

bool *mano_game_language_changed(mano_game_t *game) {
    return game == NULL ? NULL : &game->language_changed;
}

bool *mano_game_translation_available(mano_game_t *game) {
    return game == NULL ? NULL : &game->translation_available;
}

bool *mano_game_fullscreen(mano_game_t *game) {
    return game == NULL ? NULL : &game->fullscreen;
}

uint64_t *mano_game_fps_window_start_ns(mano_game_t *game) {
    return game == NULL ? NULL : &game->fps_window_start_ns;
}

uint64_t *mano_game_last_frame_ns(mano_game_t *game) {
    return game == NULL ? NULL : &game->last_frame_ns;
}

float *mano_game_fps(mano_game_t *game) {
    return game == NULL ? NULL : &game->fps;
}

uint32_t *mano_game_fps_frame_count(mano_game_t *game) {
    return game == NULL ? NULL : &game->fps_frame_count;
}

mano_texture_id_t *mano_game_github_icon(mano_game_t *game) {
    return game == NULL ? NULL : &game->github_icon;
}

// Internal setters shared with game_core.c.
void mano_game_set_app(mano_game_t *game, const mano_app_t *value) {
    if (game != NULL) {
        game->app = value;
    }
}

void mano_game_set_gpu(mano_game_t *game, const mano_renderer_t *value) {
    if (game != NULL) {
        game->gpu = value;
    }
}

void mano_game_set_ui(mano_game_t *game, const mano_context_t *value) {
    if (game != NULL) {
        game->ui = value;
    }
}

void mano_game_set_audio(mano_game_t *game, const mano_audio_t *value) {
    if (game != NULL) {
        game->audio = value;
    }
}

void mano_game_set_assets(mano_game_t *game, const mano_asset_cache_t *value) {
    if (game != NULL) {
        game->assets = value;
    }
}

void mano_game_set_tasks(mano_game_t *game, const mano_task_pool_t *value) {
    if (game != NULL) {
        game->tasks = value;
    }
}

void mano_game_set_online_tasks(mano_game_t *game,
                                const mano_task_pool_t *value) {
    if (game != NULL) {
        game->online_tasks = value;
    }
}

void mano_game_set_version(mano_game_t *game, const char *version) {
    if (game != NULL) {
        mano_game_set_owned_text(&game->version, version,
                                 version == NULL ? 0U : strlen(version));
    }
}

void mano_game_set_recover_root(mano_game_t *game, const char *value) {
    if (game != NULL) {
        free(game->recover_root);
        game->recover_root = value;
    }
}

char *mano_game_take_recover_root(mano_game_t *game) {
    char *root = NULL;

    if (game != NULL) {
        root = game->recover_root;
        game->recover_root = NULL;
    }

    return root;
}

void mano_game_set_owned_text(char **slot, const char *text, size_t size) {
    char *copy = NULL;

    if (slot == NULL) {
        return;
    }

    if (text != NULL && size != 0U) {
        copy = malloc(size + 1U);

        if (copy != NULL) {
            memcpy(copy, text, size);
            copy[size] = '\0';
        }
    }

    free(*slot);
    *slot = copy;
}

void mano_game_set_transient_text(char *out, size_t capacity, const char *text,
                                  size_t size) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    if (text == NULL) {
        size = 0U;
    } else if (size == 0U) {
        size = strlen(text);
    }

    if (size >= capacity) {
        size = capacity - 1U;
    }

    if (size > 0U) {
        memcpy(out, text, size);
    }

    out[size] = '\0';
}
