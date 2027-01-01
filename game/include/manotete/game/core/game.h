#ifndef MANO_GAME_CORE_GAME_H
#define MANO_GAME_CORE_GAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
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

// Forward declarations for subsystems owned by other game modules.
typedef struct mano_store mano_store_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_screen_host mano_screen_host_t;
typedef struct mano_editor_host mano_editor_host_t;
typedef struct mano_script_editor_host mano_script_editor_host_t;
typedef struct mano_script_work_host mano_script_work_host_t;
typedef struct mano_lobby_host mano_lobby_host_t;
typedef struct mano_settings_state mano_settings_state_t;
typedef struct mano_join_state mano_join_state_t;
typedef struct mano_new_game_state mano_new_game_state_t;
typedef struct mano_role_select_state mano_role_select_state_t;
typedef struct mano_card_list_page mano_card_list_page_t;
typedef struct mano_character_state mano_character_state_t;
typedef struct mano_map_state mano_map_state_t;
typedef struct mano_scene_state mano_scene_state_t;
typedef struct mano_play_view mano_play_view_t;
typedef struct mano_overlay_state mano_overlay_state_t;
typedef struct mano_recording_manager_state mano_recording_manager_state_t;
typedef struct mano_about_state mano_about_state_t;
typedef struct mano_session mano_session_t;
typedef struct mano_server_browser mano_server_browser_t;
typedef struct mano_net_driver mano_net_driver_t;
typedef struct mano_play_music_director mano_play_music_director_t;
typedef struct mano_play_music_arbitrator mano_play_music_arbitrator_t;
typedef struct mano_import_job mano_import_job_t;
typedef struct mano_play_driver mano_play_driver_t;

/// Everything one running game instance owns; all mutations go through its
/// own functions or those of its composed subcomponents.
typedef struct mano_game mano_game_t;

/// Creates a bare game instance holding only its own state; no engine service
/// is started until `mano_game_configure`.
/// @return The new handle, or NULL on allocation failure.
mano_game_t *mano_game_create(void);

/// Shuts down every service and releases the handle. NULL is a no-op.
void mano_game_destroy(mano_game_t *game);

/// Wires the window, renderer, UI, audio and version, then loads saved state
/// and starts the background services.
/// @return True on success; false when `source->ui` is NULL or startup I/O
/// fails.
bool mano_game_configure(mano_game_t *game, const mano_game_config_t *source);

void mano_game_handle_event(mano_game_t *game, const SDL_Event *event);
void mano_game_update(mano_game_t *game, const mano_app_frame_t *window);
void mano_game_draw(mano_game_t *game, const mano_app_frame_t *frame);

void mano_game_set_screen(mano_game_t *game, mano_screen_t screen);
mano_screen_t mano_game_current_screen(const mano_game_t *game);
void mano_game_dispatch_screen(mano_game_t *game);
void mano_game_update_transition(mano_game_t *game);
void mano_game_release_pending_assets(mano_game_t *game);

void mano_game_stop_music(mano_game_t *game);
void mano_game_save_settings(mano_game_t *game);

/// Loads the saved settings and user data, then applies any stored lobby
/// character renames to the settings.
/// @return True when at least one stored rename changed the settings, so the
/// caller knows to save them back.
bool mano_game_load_settings_and_store(mano_game_t *game);

void mano_game_load_user_data(mano_game_t *game);

bool mano_game_remap_lobby_character(mano_game_t *game, const char *old_id,
                                     size_t old_id_size, const char *new_id,
                                     size_t new_id_size);

void mano_game_apply_title(mano_game_t *game);
void mano_game_apply_display_mode(mano_game_t *game, int display_mode);

/// Resolves `relative` against the user data directory.
/// @return OK and the absolute path, which the caller frees; ERR_INVALID or
/// ERR_ALLOC on failure.
mano_text_result_t mano_game_absolute_path(const mano_game_t *game,
                                           const char *relative);

void mano_game_forget_texture(const mano_game_t *game, const char *relative);

mano_texture_id_t mano_game_resolve_texture(const mano_game_t *game,
                                            const char *relative);

void mano_game_show_error(mano_game_t *game, const char *title,
                          size_t title_size, const char *message,
                          size_t message_size);

void mano_game_clear_departed_screen_dialogs(mano_game_t *game);

void mano_game_begin_session_recording(mano_game_t *game);
void mano_game_end_session_recording(mano_game_t *game);

void mano_game_start_recording_playback(mano_game_t *game,
                                        const char *directory);

void mano_game_stop_recording_playback(mano_game_t *game);
void mano_game_request_replay_seek(mano_game_t *game, double seconds);
void mano_game_request_replay_pause_toggle(mano_game_t *game);
void mano_game_update_recording_flow(mano_game_t *game);
bool mano_game_play_screen_active(const mano_game_t *game);
void mano_game_refresh_menu_background(mano_game_t *game);
void mano_game_update_menu_background(mano_game_t *game);
void mano_game_stop_menu_background(mano_game_t *game);
void mano_game_draw_menu_background(mano_game_t *game);
void mano_game_close_served_room(mano_game_t *game, const char *reason_key);

/// Borrowed room and driver currently feeding the play screen, or NULL when
/// no live session or playback is active.
const mano_play_room_t *
mano_game_active_play_room_const(const mano_game_t *game);

const mano_play_driver_t *
mano_game_active_play_driver_const(const mano_game_t *game);

void mano_game_set_active_play(mano_game_t *game, const mano_play_room_t *room,
                               const mano_play_driver_t *driver);

/// Closes every switchable play layer except modals; returns whether any was
/// open.
bool mano_game_close_play_layers(mano_game_t *game);

/// Closes the room, releases the active session and clears its play state.
void mano_game_lobby_leave(mano_game_t *game);

/// Stops session music and runs `mano_game_lobby_leave`; used when a screen
/// switch leaves the session screens.
void mano_game_leave_session_screen(mano_game_t *game);

/// Reports an unexpected session closure on a session screen: returns to the
/// main menu and shows the localized reason once.
void mano_game_report_session_closed(mano_game_t *game);

/// Menu entry points that first release any leftover session.
void mano_game_lobby_enter_new(mano_game_t *game);
void mano_game_lobby_enter_join(mano_game_t *game);

bool mano_game_start_host(mano_game_t *game);
bool mano_game_start_join(mano_game_t *game);

void mano_game_start_import(mano_game_t *game, mano_dialog_kind_t kind,
                            const char *path, size_t path_size);

void mano_game_poll_import(mano_game_t *game);
void mano_game_execute_delete(mano_game_t *game);

void mano_game_set_text_field(char *out, size_t capacity, const char *text,
                              size_t size);

/// @return Index of the floor matching a remembered storey, or 0 when none
/// matches; false when `floors` is empty (signalled by `found == false`).
bool mano_game_remembered_floor_index(const float *floors, size_t floor_count,
                                      bool has_remembered, float remembered,
                                      size_t *out_index);

/// Builds a safe package file name from an entity name and id.
mano_text_result_t mano_game_package_export_filename(const char *name,
                                                     const char *id,
                                                     const char *extension);

/// Core subcomponents, borrowed from `game`.
mano_screen_router_t *mano_game_screens(mano_game_t *game);

mano_dialog_host_t *mano_game_dialogs(mano_game_t *game);
mano_package_flow_t *mano_game_packages(mano_game_t *game);
mano_menu_backdrop_t *mano_game_backdrop(mano_game_t *game);
mano_recording_flow_t *mano_game_recordings(mano_game_t *game);
mano_lobby_form_t *mano_game_lobby(mano_game_t *game);
const mano_game_hooks_t *mano_game_hooks(const mano_game_t *game);
void mano_game_set_hooks(mano_game_t *game, const mano_game_hooks_t *hooks);

/// Engine services, borrowed from `game`.
mano_app_t *mano_game_app(const mano_game_t *game);

mano_renderer_t *mano_game_gpu(const mano_game_t *game);
mano_context_t *mano_game_ui(const mano_game_t *game);
mano_audio_t *mano_game_audio(const mano_game_t *game);
mano_asset_cache_t *mano_game_assets(const mano_game_t *game);
mano_store_t *mano_game_data(const mano_game_t *game);
void mano_game_set_data(mano_game_t *game, const mano_store_t *store);
mano_task_pool_t *mano_game_tasks(const mano_game_t *game);
mano_task_pool_t *mano_game_online_tasks(const mano_game_t *game);

mano_play_music_arbitrator_t *
mano_game_music_arbitrator(const mano_game_t *game);

mano_play_music_director_t *mano_game_music(const mano_game_t *game);

void mano_game_set_music_arbitrator(
    mano_game_t *game, const mano_play_music_arbitrator_t *arbitrator);

void mano_game_set_music_director(mano_game_t *game,
                                  const mano_play_music_director_t *director);

mano_session_t *mano_game_session(const mano_game_t *game);
void mano_game_set_session(mano_game_t *game, mano_session_t *session);
mano_server_browser_t *mano_game_server_browser(const mano_game_t *game);
mano_net_driver_t *mano_game_session_driver(const mano_game_t *game);
mano_import_job_t *mano_game_import_job(const mano_game_t *game);
void **mano_game_import_job_slot(mano_game_t *game);

/// UI hosts, borrowed from `game`.
mano_screen_host_t *mano_game_screens_ui(mano_game_t *game);

mano_editor_host_t *mano_game_editors_ui(mano_game_t *game);
mano_script_editor_host_t *mano_game_script_ui(mano_game_t *game);
mano_script_work_host_t *mano_game_script_work_ui(mano_game_t *game);
mano_lobby_host_t *mano_game_lobby_ui(mano_game_t *game);
void mano_game_set_screens_ui(mano_game_t *game,
                              const mano_screen_host_t *host);
void mano_game_set_editors_ui(mano_game_t *game,
                              const mano_editor_host_t *host);

void mano_game_set_script_ui(mano_game_t *game,
                             const mano_script_editor_host_t *host);

void mano_game_set_script_work_ui(mano_game_t *game,
                                  const mano_script_work_host_t *host);

void mano_game_set_lobby_ui(mano_game_t *game, const mano_lobby_host_t *host);

/// UI view states and their ownership slots.
mano_settings_state_t **mano_game_settings_view_slot(mano_game_t *game);

mano_join_state_t **mano_game_join_view_slot(mano_game_t *game);
mano_new_game_state_t **mano_game_new_view_slot(mano_game_t *game);
mano_role_select_state_t **mano_game_role_view_slot(mano_game_t *game);
mano_card_list_page_t **mano_game_editor_view_slot(mano_game_t *game);
mano_character_state_t **mano_game_character_view_slot(mano_game_t *game);
mano_map_state_t **mano_game_map_view_slot(mano_game_t *game);
mano_scene_state_t **mano_game_scene_view_slot(mano_game_t *game);
mano_script_state_t **mano_game_script_view_slot(mano_game_t *game);
mano_play_view_t **mano_game_play_view_slot(mano_game_t *game);
mano_overlay_state_t **mano_game_overlays_slot(mano_game_t *game);

mano_recording_manager_state_t **
mano_game_recording_view_slot(mano_game_t *game);

mano_settings_state_t *mano_game_settings_view(const mano_game_t *game);
mano_join_state_t *mano_game_join_view(const mano_game_t *game);
mano_new_game_state_t *mano_game_new_view(const mano_game_t *game);
mano_role_select_state_t *mano_game_role_view(const mano_game_t *game);
mano_card_list_page_t *mano_game_editor_view(const mano_game_t *game);
mano_character_state_t *mano_game_character_view(const mano_game_t *game);
mano_map_state_t *mano_game_map_view(const mano_game_t *game);
mano_scene_state_t *mano_game_scene_view(const mano_game_t *game);
mano_script_state_t *mano_game_script_view(const mano_game_t *game);
void mano_game_set_script_view(mano_game_t *game,
                               const mano_script_state_t *view);
mano_play_view_t *mano_game_play_view(const mano_game_t *game);
void mano_game_set_play_view(mano_game_t *game, const mano_play_view_t *view);
mano_overlay_state_t *mano_game_overlays(const mano_game_t *game);

mano_recording_manager_state_t *
mano_game_recording_view(const mano_game_t *game);

/// Mutable editor state and per-game transient fields.
mano_character_editor_state_t *mano_game_character_editor(mano_game_t *game);

mano_map_editor_state_t *mano_game_map_editor(mano_game_t *game);
mano_script_editor_state_t *mano_game_script_editor(mano_game_t *game);

const mano_script_editor_state_t *
mano_game_script_editor_const(const mano_game_t *game);

mano_settings_t *mano_game_settings(mano_game_t *game);
const mano_settings_t *mano_game_settings_const(const mano_game_t *game);
const char *mano_game_settings_path(const mano_game_t *game);
const char *mano_game_version(const mano_game_t *game);
mano_about_state_t *mano_game_about(mano_game_t *game);
mano_character_t *mano_game_current_character(mano_game_t *game);
mano_map_t *mano_game_current_map(mano_game_t *game);
mano_scene_t *mano_game_current_scene(mano_game_t *game);
char *mano_game_nickname_buffer(mano_game_t *game);

size_t *mano_game_delete_index(mano_game_t *game);
mano_delete_kind_t *mano_game_delete_type(mano_game_t *game);
bool *mano_game_delete_confirm_open(mano_game_t *game);
float *mano_game_return_menu_confirm_alpha(mano_game_t *game);
bool *mano_game_return_menu_confirm_open(mano_game_t *game);
float *mano_game_import_phase(mano_game_t *game);
bool *mano_game_language_changed(mano_game_t *game);
bool *mano_game_translation_available(mano_game_t *game);
bool *mano_game_fullscreen(mano_game_t *game);
uint64_t *mano_game_fps_window_start_ns(mano_game_t *game);
uint64_t *mano_game_last_frame_ns(mano_game_t *game);
float *mano_game_fps(mano_game_t *game);
uint32_t *mano_game_fps_frame_count(mano_game_t *game);
mano_texture_id_t *mano_game_github_icon(mano_game_t *game);

#endif // MANO_GAME_CORE_GAME_H
