#ifndef MANO_GAME_NET_SESSION_PRIVATE_H
#define MANO_GAME_NET_SESSION_PRIVATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/host.h"
#include "manotete/game/net/session.h"

/// Borrowed client transport host owned by `session`, or NULL.
mano_host_t *mano_session_private_client_host(mano_session_t *session);

/// Records the ticks of the last received packet and returns the previous one.
uint64_t mano_session_private_note_receive(mano_session_t *session,
                                           uint64_t ticks);

/// Dispatches one polled client transport event to the session.
void mano_session_private_client_event(mano_event_kind_t kind, uint32_t peer,
                                       uint32_t type, const void *data,
                                       size_t size, void *user);

/// Updates the stage of `session`.
void mano_session_private_set_stage(mano_session_t *session,
                                    mano_session_stage_t stage);

/// Marks the session closed with a localized error key.
void mano_session_private_fail(mano_session_t *session, const char *key,
                               size_t key_size);

/// Starts a reliable UDP connection of the session's client host to
/// `host:port`.
mano_status_t mano_session_private_client_connect(mano_session_t *session,
                                                  const char *host,
                                                  uint16_t port);

/// @return Borrowed server aggregate data owned by `session`, or NULL.
void *mano_session_private_server_data(mano_session_t *session);

/// @return Malloc'ed cached path of the available resource `(owner, rel)`,
/// or NULL when the resource is absent; caller frees.
char *mano_session_private_resource_path(const mano_session_t *session,
                                         uint32_t owner, const char *rel,
                                         size_t rel_size);

/// Reads the cached text of the available resource `(owner, rel)`.
/// @return OK and a malloc'ed NUL-terminated string, caller frees.
mano_text_result_t
mano_session_private_resource_text(const mano_session_t *session,
                                   uint32_t owner, const char *rel,
                                   size_t rel_size);

#endif // MANO_GAME_NET_SESSION_PRIVATE_H
