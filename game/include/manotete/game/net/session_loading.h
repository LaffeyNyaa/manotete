#ifndef MANO_GAME_NET_SESSION_LOADING_H
#define MANO_GAME_NET_SESSION_LOADING_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/session.h"

/// @return Localized title key for `reason` on the loading screen.
const char *mano_session_wait_title(mano_accept_wait_t reason);

/// Formats the detail line of the current wait into `out`.
void mano_session_wait_detail(const mano_session_t *session, char *out,
                              size_t capacity);

/// Formats transfer speed and pending sync statistics into `out`.
void mano_session_format_sync_stats(const mano_session_t *session, char *out,
                                    size_t capacity);

/// Updates the loading screen title, detail, progress and error fields.
void mano_session_update_loading(mano_session_t *session);

/// Updates the displayed transfer speed over a one-second window.
void mano_session_update_speed(mano_session_t *session, uint64_t now);

/// Records a non-fatal voice failure in the loading screen's error line.
void mano_session_note_voice_failure(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_LOADING_H
