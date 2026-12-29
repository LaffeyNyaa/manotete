#ifndef MANO_GAME_NET_SESSION_SCRIPTS_H
#define MANO_GAME_NET_SESSION_SCRIPTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// @return Localized feedback key for `reason`.
const char *mano_session_script_error_key(uint8_t reason);

/// @return Localized feedback key for a snapshot build `status`.
const char *mano_session_script_build_key(uint8_t status);

/// Packs a self-contained snapshot archive for `name` from the local library
/// and queues it for upload to the room.
void mano_session_scripts_submit_add(mano_session_t *session, const char *name,
                                     size_t name_size);

/// Requests removal of `name` from the room.
void mano_session_scripts_submit_remove(mano_session_t *session,
                                        const char *name, size_t name_size);

/// Requests playback of `name`, optionally teleporting to `teleport_scene`.
void mano_session_scripts_submit_play(mano_session_t *session, const char *name,
                                      size_t name_size, bool has_teleport_scene,
                                      int32_t teleport_scene);

/// Requests stopping the active script playback.
void mano_session_scripts_submit_stop(mano_session_t *session);

/// Drains worker-built snapshots and offers their archives to the room.
void mano_session_scripts_pump(mano_session_t *session);

/// Updates the room's script readiness from the latest peer reports.
void mano_session_scripts_update(mano_session_t *session);

/// @return Borrowed pending upload row for `name`, or NULL.
mano_pending_script_upload_t *
mano_session_scripts_pending_upload(mano_session_t *session, const char *name,
                                    size_t name_size);

#endif // MANO_GAME_NET_SESSION_SCRIPTS_H
