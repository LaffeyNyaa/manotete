#ifndef MANO_GAME_CORE_DIALOG_HOST_H
#define MANO_GAME_CORE_DIALOG_HOST_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL3/SDL.h>

#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/hooks.h"

/// Owns native file dialogs and the shared error dialog state.
typedef struct mano_dialog_host mano_dialog_host_t;

/// Creates a dialog host using `hooks` to start jobs and report errors.
mano_dialog_host_t *mano_dialog_host_create(const mano_game_hooks_t *hooks);

/// Releases the dialog lock, strings and handle. NULL is a no-op.
void mano_dialog_host_destroy(mano_dialog_host_t *host);

/// Opens a native open-file dialog, ignoring a second request while one is
/// already active.
void mano_dialog_host_open_dialog(mano_dialog_host_t *host,
                                  mano_dialog_kind_t kind,
                                  const char *filter_key,
                                  size_t filter_key_size, const char *pattern,
                                  size_t pattern_size);

/// Opens a native save-file dialog; `suggested_name` is only used on Windows,
/// where SDL treats a bare name as an initial file name.
void mano_dialog_host_open_save_dialog(
    mano_dialog_host_t *host, mano_dialog_kind_t kind, const char *filter_key,
    size_t filter_key_size, const char *pattern, size_t pattern_size,
    const char *suggested_name, size_t suggested_name_size);

/// Takes the path a finished dialog stored and starts the matching job.
void mano_dialog_host_process_dialog_result(mano_dialog_host_t *host);

/// Shows the shared error dialog so file and export failures never stack
/// several overlapping popups.
void mano_dialog_host_show_error(mano_dialog_host_t *host, const char *title,
                                 size_t title_size, const char *message,
                                 size_t message_size);

/// Pumps asynchronous file-operation failures into the shared error dialog.
void mano_dialog_host_pump_file_failures(mano_dialog_host_t *host);

bool mano_dialog_host_error_open(const mano_dialog_host_t *host);
void mano_dialog_host_set_error_open(mano_dialog_host_t *host, bool value);

/// @return Borrowed SDL mutex guarding the active dialog.
SDL_Mutex *mano_dialog_host_mutex(const mano_dialog_host_t *host);

mano_dialog_kind_t mano_dialog_host_active_kind(const mano_dialog_host_t *host);

void mano_dialog_host_set_active_kind(mano_dialog_host_t *host,
                                      mano_dialog_kind_t kind);

/// @return Borrowed mutable path buffer holding the last dialog result.
char *mano_dialog_host_path(mano_dialog_host_t *host);

/// @return Borrowed localized filter label.
const char *mano_dialog_host_filter_name(const mano_dialog_host_t *host);

/// @return Borrowed filter pattern.
const char *mano_dialog_host_filter_pattern(const mano_dialog_host_t *host);

/// @return Borrowed SDL filter descriptor for `SDL_Show*FileDialog`.
const SDL_DialogFileFilter *
mano_dialog_host_filter(const mano_dialog_host_t *host);

#endif // MANO_GAME_CORE_DIALOG_HOST_H
