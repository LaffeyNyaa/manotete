#ifndef MANO_GAME_NET_SERVER_SCRIPTS_H
#define MANO_GAME_NET_SERVER_SCRIPTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_state.h"

/// @return Borrowed script with `name`, or NULL.
mano_server_script_t *mano_server_find_script(mano_server_state_t *state,
                                              const char *name,
                                              size_t name_size);

/// @return Borrowed script from the add generation `generation`, or NULL.
mano_server_script_t *
mano_server_find_script_generation(mano_server_state_t *state,
                                   uint32_t generation);

/// Adds a script from the host's own library under `name`.
/// @return OK when accepted; on refusal the room is unchanged.
mano_status_t mano_server_script_add(mano_server_state_t *state,
                                     const char *name, size_t name_size);

/// Removes `name`, stopping its playback first when active.
mano_status_t mano_server_script_remove(mano_server_state_t *state,
                                        const char *name, size_t name_size);

/// Publishes the files of a prepared snapshot script into the room catalog.
void mano_server_script_publish(mano_server_state_t *state,
                                uint32_t generation);

/// @return True when `script` is published and every joined peer has it.
bool mano_server_script_ready(const mano_server_state_t *state,
                              const mano_server_script_t *script);

/// @return True when every added script is ready.
bool mano_server_scripts_ready(const mano_server_state_t *state);

/// Sends the room's script list to `peer_id`.
void mano_server_script_list_send(mano_server_state_t *state, uint32_t peer_id);

/// Sends a script action result to the requesting admin.
void mano_server_script_result(mano_server_state_t *state, uint32_t peer_id,
                               uint8_t action, uint8_t reason, const char *name,
                               size_t name_size);

/// Advances script uploads and snapshot preparation; expires stalled uploads.
void mano_server_script_update(mano_server_state_t *state);

/// Starts playback of `name` and sends its first line to every peer.
void mano_server_script_play(mano_server_state_t *state, uint32_t peer_id,
                             const char *name, size_t name_size,
                             bool has_teleport_scene, int32_t teleport_scene);

/// Stops the active playback and restores the room's own music.
void mano_server_script_stop(mano_server_state_t *state);

/// Advances the active playback to the next line on server-owned timing.
void mano_server_script_playback_update(mano_server_state_t *state);

/// Builds the script state payload and the current line payload.
mano_message_script_state_t
mano_server_script_state_message(const mano_server_state_t *state);

mano_status_t mano_server_script_line_message(const mano_server_state_t *state,
                                              mano_message_script_line_t *out);

#endif // MANO_GAME_NET_SERVER_SCRIPTS_H
