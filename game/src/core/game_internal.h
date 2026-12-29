#ifndef MANO_GAME_CORE_GAME_INTERNAL_H
#define MANO_GAME_CORE_GAME_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/core/hooks.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/play/room_types.h"

typedef struct mano_session_config mano_session_config_t;

/// Private definition shared by game.c and game_accessors.c; the installed
/// manotete/game/core/game.h keeps `mano_game_t` opaque.
struct mano_game {
    mano_game_hooks_t hooks;

    // Core subcomponents.
    mano_screen_router_t *screens;
    mano_dialog_host_t *dialogs;
    mano_package_flow_t *packages;
    mano_menu_backdrop_t *backdrop;
    mano_recording_flow_t *recordings;
    mano_lobby_form_t *lobby;

    // Engine services.
    mano_app_t *app;
    mano_renderer_t *gpu;
    mano_context_t *ui;
    mano_audio_t *audio;
    mano_asset_cache_t *assets;
    mano_store_t *data;
    mano_task_pool_t *tasks;
    mano_task_pool_t *online_tasks;
    void *music_arbitrator;
    void *music;
    void *session;
    void *server_browser;
    void *session_driver;
    void *import_job;
    const mano_play_room_t *active_play_room;
    const mano_play_driver_t *active_play_driver;
    char *version;
    char *settings_path;
    char *recover_root;

    // UI hosts.
    void *screens_ui;
    void *editors_ui;
    void *script_ui;
    void *script_work_ui;
    void *lobby_ui;

    // UI view states and their ownership slots.
    mano_settings_state_t *settings_view;
    mano_join_state_t *join_view;
    mano_new_game_state_t *new_view;
    mano_role_select_state_t *role_view;
    mano_card_list_page_t *editor_view;
    mano_character_state_t *character_view;
    mano_map_state_t *map_view;
    mano_scene_state_t *scene_view;
    mano_script_state_t *script_view;
    mano_play_view_t *play_view;
    mano_overlay_state_t *overlays;
    mano_recording_manager_state_t *recording_view;

    // Mutable editor and transient state.
    mano_settings_t settings;
    void *about;
    mano_character_editor_state_t character_editor;
    mano_map_editor_state_t map_editor;
    mano_script_editor_state_t script_editor;
    char nickname_buffer[MANO_NAME_CAPACITY];
    mano_character_t *current_character;
    mano_map_t *current_map;
    mano_scene_t *current_scene;

    size_t delete_index;
    mano_delete_kind_t delete_type;
    bool delete_confirm_open;
    float return_menu_confirm_alpha;
    bool return_menu_confirm_open;
    float import_phase;
    bool language_changed;
    bool translation_available;
    bool fullscreen;
    uint64_t fps_window_start_ns;
    uint64_t last_frame_ns;
    float fps;
    uint32_t fps_frame_count;
    mano_texture_id_t github_icon;
};

void mano_game_set_owned_text(char **slot, const char *text, size_t size);

void mano_game_session_configure_voice(mano_session_config_t *config,
                                       const mano_settings_t *saved,
                                       const char *missing_tts_key,
                                       const char *missing_mt_key);

void mano_game_session_configure_bots(mano_session_config_t *config,
                                      const mano_settings_t *saved);

void mano_game_set_transient_text(char *out, size_t capacity, const char *text,
                                  size_t size);

#endif // MANO_GAME_CORE_GAME_INTERNAL_H
