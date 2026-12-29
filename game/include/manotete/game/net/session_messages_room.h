#ifndef MANO_GAME_NET_SESSION_MESSAGES_ROOM_H
#define MANO_GAME_NET_SESSION_MESSAGES_ROOM_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// @return Borrowed cache path for a script asset rel, empty when missing.
const char *mano_session_script_asset_path(const mano_session_t *session,
                                           const char *rel, size_t rel_size);

/// Applies a roles message to the room and role catalog.
void mano_session_apply_roles_message(mano_session_t *session, const void *data,
                                      size_t size);

/// Applies `MANO_MSG_WELCOME`.
void mano_session_apply_welcome(mano_session_t *session, const void *data,
                                size_t size);

/// Applies `MANO_MSG_REJECT`, storing the localized error key.
void mano_session_apply_reject(mano_session_t *session, const void *data,
                               size_t size);

/// Applies `MANO_MSG_ROOM_CLOSED`.
void mano_session_apply_room_closed(mano_session_t *session, const void *data,
                                    size_t size);

/// Applies the variable-length room snapshot packet.
void mano_session_apply_room_state_packet(mano_session_t *session,
                                          const void *data, size_t size);

/// Applies `MANO_MSG_ENTER_ACCEPTED`, marking the local player as in game.
void mano_session_apply_enter_accepted(mano_session_t *session,
                                       const void *data, size_t size);

/// Applies `MANO_MSG_WAIT_STATUS`.
void mano_session_apply_wait_status(mano_session_t *session, const void *data,
                                    size_t size);

/// Applies `MANO_MSG_CHAT` and `MANO_MSG_BROADCAST` to the room history.
void mano_session_apply_chat(mano_session_t *session, uint32_t type,
                             const void *data, size_t size);

/// Applies `MANO_MSG_COOLDOWN` and the batched cooldown packet.
void mano_session_apply_cooldown(mano_session_t *session, const void *data,
                                 size_t size);

void mano_session_apply_cooldown_batch(mano_session_t *session,
                                       const void *data, size_t size);

/// Applies a script state or script line packet.
void mano_session_apply_script_state(mano_session_t *session, const void *data,
                                     size_t size);

void mano_session_apply_script_line(mano_session_t *session, const void *data,
                                    size_t size);

void mano_session_apply_script_list(mano_session_t *session, const void *data,
                                    size_t size);

void mano_session_apply_script_result(mano_session_t *session, const void *data,
                                      size_t size);

/// Applies `MANO_MSG_GLOBAL_MUSIC`.
void mano_session_apply_global_music(mano_session_t *session, const void *data,
                                     size_t size);

#endif // MANO_GAME_NET_SESSION_MESSAGES_ROOM_H
