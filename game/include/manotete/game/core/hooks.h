#ifndef MANO_GAME_CORE_HOOKS_H
#define MANO_GAME_CORE_HOOKS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/core/text_list_types.h"

/// Visits one recording directory the library knows about.
typedef void (*mano_game_recording_visitor_t)(const char *directory,
                                              size_t directory_size,
                                              bool playable, void *user);

/// Connections from the core orchestration to the game's UI, net, play,
/// recording and editor subsystems, which own their own handles and state.
/// Every callback is optional; the core checks for NULL before calling.
typedef struct mano_game_hooks {
    void *user;

    /// Starts the job matching a finished native file dialog.
    void (*on_dialog_job)(void *user, mano_dialog_kind_t kind, const char *path,
                          size_t path_size);

    /// Shows the shared error dialog with a localized title and body.
    void (*on_error)(void *user, const char *title, size_t title_size,
                     const char *message, size_t message_size);

    /// Resets modal state belonging to the screen just left.
    void (*clear_departed_dialogs)(void *user);

    /// Draws one screen's contents.
    void (*draw_screen)(void *user, mano_screen_t screen);

    /// Draws the frame's overlays and reports whether any overlay blocks input.
    void (*draw_overlays)(void *user);

    bool (*overlay_blocking)(void *user);

    /// Releases cached textures held by one screen.
    void (*release_screen_assets)(void *user, mano_screen_t screen);

    /// Clears the shared texture cache once the frame is covered.
    void (*clear_assets)(void *user);

    /// Whether every path in `paths` is in VRAM.
    bool (*screen_paths_ready)(void *user, const mano_text_list_t *paths);

    /// Side effects of entering and leaving a screen.
    void (*on_screen_enter)(void *user, mano_screen_t screen,
                            mano_screen_t from);

    void (*on_screen_leave)(void *user, mano_screen_t screen, mano_screen_t to);
    void (*on_session_leave)(void *user, mano_screen_t from, mano_screen_t to);

    /// Stops the main-menu recording backdrop when a screen that owns the
    /// stage opens; refreshes it when the menu comes back.
    void (*stop_menu_background)(void *user);
    void (*refresh_menu_background)(void *user);

    /// Recording library construction and maintenance. `library_create`
    /// returns an opaque handle owned by the caller's recording subsystem.
    void *(*library_create)(void *user, const char *root, size_t root_size);

    void (*library_destroy)(void *user, void *library);
    void (*recover_recordings)(void *user, const char *root, size_t root_size);
    bool (*library_busy)(void *user);
    bool (*recorder_active)(void *user);
    void (*library_refresh)(void *user);
    void (*library_update)(void *user);

    void (*library_prune_short)(void *user,
                                const mano_text_list_t *protected_paths);

    void (*library_entries)(void *user, mano_game_recording_visitor_t visitor,
                            void *visitor_user);

    /// Menu backdrop construction and frame updates; the handle is opaque to
    /// the core and owned by the caller's UI subsystem.
    void *(*menu_background_create)(void *user, const char *directory,
                                    size_t directory_size);

    void (*menu_background_destroy)(void *user, void *background);

    void (*menu_background_update)(void *user, void *background, bool *ready,
                                   bool *failed, bool *ended);

    void (*menu_background_draw)(void *user, void *background);

    /// Recording playback, session recorder and active play wiring.
    void (*reset_play)(void *user);

    void (*set_active_play)(void *user, void *room, void *driver);
    void (*begin_session_recording)(void *user);
    void (*end_session_recording)(void *user);

    void (*recorder_update)(void *user, void *recorder, bool *finished,
                            char **directory);

    void *(*playback_create)(void *user, const char *directory,
                             size_t directory_size);

    void (*playback_destroy)(void *user, void *playback);
    void (*playback_seek)(void *user, void *playback, double seconds);
    void (*playback_toggle_pause)(void *user, void *playback);

    void (*playback_update)(void *user, void *playback, double *position,
                            double *duration, bool *loading, bool *failed,
                            bool *paused, bool *seeking, char **error);

    void (*prune_recordings)(void *user, const char *root,
                             const char *keep_directory);

    /// Borrowed directory of the active replay playback, or NULL.
    const char *(*playback_directory)(void *user);

    /// Advances script export work once per frame.
    void (*script_export_update)(void *user);

    /// Reports a localized script package message to the script view.
    void (*on_script_message)(void *user, const char *message,
                              size_t message_size);

    /// Package I/O performed on worker threads. Every out-text is allocated by
    /// the callee and released by the caller with `free`.
    mano_status_t (*package_probe)(void *user, const char *path,
                                   size_t path_size, char **out_id,
                                   char **out_name, bool *out_is_map,
                                   char **out_error);

    mano_status_t (*package_import)(void *user, const char *path,
                                    size_t path_size, bool is_map,
                                    bool overwrite, char **out_imported_id,
                                    char **out_error);

    /// Captures the entity open in the editor on the main thread; the opaque
    /// snapshot is owned by the caller and released by
    /// `release_package_export`.
    void *(*capture_package_export)(void *user, bool is_map);

    void (*release_package_export)(void *user, void *snapshot);

    mano_status_t (*package_export)(void *user, void *snapshot,
                                    const char *path, size_t path_size,
                                    bool is_map, char **out_error);

    mano_status_t (*stage_script_import)(void *user, const char *path,
                                         size_t path_size,
                                         char **out_document_json,
                                         char **out_imported_id,
                                         char **out_error);

    mano_status_t (*export_script)(void *user, const char *document_json,
                                   size_t json_size, const char *path,
                                   size_t path_size, char **out_error);

    size_t (*script_export_index)(void *user);

    mano_status_t (*script_document_json)(void *user, size_t index,
                                          char **out_json);

    void (*add_script_document)(void *user, const char *document_json,
                                size_t json_size, const char *imported_id,
                                size_t imported_id_size);

    /// Closes the room a headless server is serving, with a localized reason.
    void (*close_served_room)(void *user, const char *reason_key);
} mano_game_hooks_t;

#endif // MANO_GAME_CORE_HOOKS_H
