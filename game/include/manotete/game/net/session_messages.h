#ifndef MANO_GAME_NET_SESSION_MESSAGES_H
#define MANO_GAME_NET_SESSION_MESSAGES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/session.h"

/// Rejects client messages while the room has not been opened.
void mano_session_reject_unopened(mano_session_t *session, uint32_t peer_id);

/// Dispatches one raw transport packet to the session's message handlers.
void mano_session_handle_client_packet(mano_session_t *session,
                                       uint32_t peer_id, uint32_t type,
                                       const void *data, size_t size);

/// Sends one message to the server; returns false when not connected.
mano_status_t mano_session_client_send(mano_session_t *session, uint32_t type,
                                       const void *data, size_t size);

/// Processes a completed upload request from the pending queue.
void mano_session_pump_upload_request(mano_session_t *session);

/// Drains transport events on the client host.
void mano_session_pump_client_events(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_MESSAGES_H
