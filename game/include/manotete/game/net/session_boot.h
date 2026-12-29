#ifndef MANO_GAME_NET_SESSION_BOOT_H
#define MANO_GAME_NET_SESSION_BOOT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/net/session.h"

/// Advances the host's boot state machine: hashes boot files, binds the server,
/// prepares roles, starts voice cloning and finally connects locally.
void mano_session_boot_advance(mano_session_t *session);

/// Hashes the next queued boot file on a worker; returns true when submitted.
bool mano_session_boot_hash_next(mano_session_t *session);

/// Drains completed boot hashes into the server's digests table.
void mano_session_boot_collect(mano_session_t *session);

/// @return Boot hash paths the room needs to verify before accepting peers.
char **mano_session_boot_paths(const mano_session_t *session,
                               size_t *out_count);

/// Publishes the local room's catalog entries before serving.
void mano_session_boot_publish_local(mano_session_t *session);

/// Starts the local voice model when synthesis is enabled.
void mano_session_boot_start_voice(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_BOOT_H
