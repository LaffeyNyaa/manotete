#ifndef MANO_GAME_NET_SESSION_ROOM_H
#define MANO_GAME_NET_SESSION_ROOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/session.h"

/// Mirrors the host's catalog into the local resource store at a bounded
/// cadence.
void mano_session_room_mirror_catalog(mano_session_t *session);

/// Sets the localized loading or room error key.
void mano_session_room_set_error(mano_session_t *session, const char *key,
                                 size_t key_size);

/// Applies a decoded room snapshot to the shared room model.
void mano_session_room_apply_state(mano_session_t *session,
                                   const mano_message_room_state_t *state);

/// Applies a global music index change to the room model.
void mano_session_room_apply_music(mano_session_t *session, uint32_t index);

/// Serves a local room by starting a host session without a local player.
void mano_session_room_serve(mano_session_t *session);

/// Restores room history lines from a role history packet.
void mano_session_room_restore_history(mano_session_t *session,
                                       const void *data, size_t size);

/// Repairs inbound chat text that cannot be decoded as UTF-8.
mano_status_t mano_session_room_repair_text(mano_session_t *session,
                                            uint32_t speaker, char *text,
                                            size_t capacity);

/// Applies a chat rejection reason key to the room's moderation notice.
void mano_session_room_chat_rejected(mano_session_t *session, uint32_t reason);

#endif // MANO_GAME_NET_SESSION_ROOM_H
