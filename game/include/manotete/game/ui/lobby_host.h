#ifndef MANO_GAME_UI_LOBBY_HOST_H
#define MANO_GAME_UI_LOBBY_HOST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/new_game_online_types.h"
#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_lobby_host mano_lobby_host_t;
typedef struct mano_new_game_state mano_new_game_state_t;
typedef struct mano_online_api_state mano_online_api_state_t;
typedef struct mano_recording_manager_state mano_recording_manager_state_t;

/// Creates the lobby UI host bound to `owner`; release with
/// `mano_lobby_host_destroy`.
mano_lobby_host_t *mano_lobby_host_create(mano_game_t *owner);

/// Releases `host`; NULL is a no-op.
void mano_lobby_host_destroy(mano_lobby_host_t *host);

mano_game_t *mano_lobby_host_owner(const mano_lobby_host_t *host);

/// Closes the host role list and discards the edits made since it opened.
void mano_lobby_host_cancel_role_modal(const mano_lobby_host_t *host);

/// Closes the host role list and keeps the edited list.
void mano_lobby_host_confirm_role_modal(const mano_lobby_host_t *host);

/// Advances the fades, polls voice operations and draws the dialogs over the
/// screen; `voices_screen` tags this screen's voice operations.
void mano_lobby_host_draw(const mano_lobby_host_t *host,
                          const mano_online_api_state_t *state,
                          const char *voices_screen, size_t voices_screen_size);

/// Draws the new-game screen.
void mano_lobby_host_draw_new(const mano_lobby_host_t *host);

/// Draws the join screen.
void mano_lobby_host_draw_join(const mano_lobby_host_t *host);

/// Draws the loading screen.
void mano_lobby_host_draw_loading(const mano_lobby_host_t *host);

/// Draws the role selection screen.
void mano_lobby_host_draw_role_select(const mano_lobby_host_t *host);

/// Draws the online API config and cloned voice modals of the new-game screen.
void mano_lobby_host_draw_online_modals(const mano_lobby_host_t *host,
                                        const mano_new_game_state_t *state);

/// Draws the host role list modal while it is open or still fading out.
void mano_lobby_host_draw_role_modal(const mano_lobby_host_t *host,
                                     const mano_frame_t *frame,
                                     const mano_new_game_state_t *state);

/// Draws the saved-server list and toolbar on the join screen.
void mano_lobby_host_draw_server_list(const mano_lobby_host_t *host,
                                      float opacity, bool interactive);

/// Draws the scrollable saved-server rows inside `list_area`.
void mano_lobby_host_draw_server_rows(const mano_lobby_host_t *host,
                                      const mano_frame_t *frame,
                                      mano_rect_t list_area, float opacity,
                                      bool interactive);

/// Draws the dialog that adds a server address to the saved list.
void mano_lobby_host_draw_server_add_dialog(const mano_lobby_host_t *host,
                                            const mano_frame_t *frame,
                                            float opacity, bool interactive);

/// Draws the confirmation dialog that removes a saved server.
void mano_lobby_host_draw_server_delete_dialog(const mano_lobby_host_t *host,
                                               const mano_frame_t *frame,
                                               float opacity, bool interactive);

/// Enters the recording manager, resetting its state and starting a scan.
void mano_lobby_host_enter_recording_manager(const mano_lobby_host_t *host);

/// Draws the recording manager screen.
void mano_lobby_host_draw_recording_manager(const mano_lobby_host_t *host);

/// Clamps the recording manager selection to the current library.
void mano_lobby_host_clamp_selection(const mano_lobby_host_t *host,
                                     mano_recording_manager_state_t *state);

/// Opens the online API config modal of `dialog`, refilled from settings.
void mano_lobby_host_open_online_config(const mano_lobby_host_t *host,
                                        const mano_new_game_state_t *state,
                                        mano_online_config_dialog_t dialog);

/// Opens the configuration modal of `dialog` with a draft filled from settings.
void mano_lobby_host_open_config(const mano_lobby_host_t *host,
                                 const mano_online_api_state_t *state,
                                 mano_online_config_dialog_t dialog);

/// Opens the host role list, snapshotting the prepared roles.
void mano_lobby_host_open_role_modal(const mano_lobby_host_t *host,
                                     mano_new_game_state_t *state);

/// Drops prepared host roles whose character has been deleted.
void mano_lobby_host_prune_missing_roles(const mano_lobby_host_t *host);

/// Fills the checked and enabled states of the speech, translation and bots
/// rows; returns whether a stored option changed and must be saved.
bool mano_lobby_host_sync_voice_options(const mano_lobby_host_t *host,
                                        mano_voice_row_state_t *rows);

/// Applies a click on the translation switch and persists it at once.
void mano_lobby_host_toggle_online(const mano_lobby_host_t *host,
                                   mano_online_config_dialog_t dialog);

/// Applies a click on the inline online switch of one voice row.
void mano_lobby_host_toggle_voice_online(const mano_lobby_host_t *host,
                                         mano_online_config_dialog_t dialog);

/// Applies a click on the main switch of one voice row.
void mano_lobby_host_toggle_voice_row(const mano_lobby_host_t *host,
                                      mano_online_config_dialog_t dialog);

#endif // MANO_GAME_UI_LOBBY_HOST_H
