#ifndef MANO_GAME_NET_SESSION_H
#define MANO_GAME_NET_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/driver_types.h"
#include "manotete/game/play/room.h"

/// One live network session: a host's server, a joining client, or both on the
/// serving machine. Owns its transport hosts and every state block borrowed
/// through `mano_session_context`.
typedef struct mano_session mano_session_t;

/// Creates a session for `config`; the caller frees it with
/// `mano_session_destroy`.
mano_session_t *mano_session_create(const mano_session_config_t *config);

/// Closes the room and releases everything owned by `session`.
void mano_session_destroy(mano_session_t *session);

/// Advances both sides of the session by one frame.
void mano_session_update(mano_session_t *session);

/// @return The shared plain C session data, or NULL.
mano_session_context_t *mano_session_context(mano_session_t *session);

/// Tells every connected peer why the room is going away and drops them.
void mano_session_close_room(mano_session_t *session, const char *reason_key,
                             size_t reason_size);

/// @return OK and the localized session error text, which the caller frees;
/// ERR_NOT_FOUND when the session holds no error.
mano_text_result_t mano_session_error_text(const mano_session_t *session);

/// @return The shared room model the play screen draws, or NULL.
const mano_play_room_t *mano_session_room_const(const mano_session_t *session);

/// @return The mutable room model, or NULL.
mano_play_room_t *mano_session_room(mano_session_t *session);

/// @return The current stage of the session.
mano_session_stage_t mano_session_stage(const mano_session_t *session);

/// @return True when this machine watches the room without playing.
bool mano_session_observer_mode(const mano_session_t *session);

/// @return True when the local player may send chat.
bool mano_session_can_speak(const mano_session_t *session);

/// @return Milliseconds left on the local player's scene cooldown at `now_ms`.
uint32_t mano_session_cooldown_remaining(const mano_session_t *session,
                                         uint64_t now_ms);

/// Sends one chat utterance with the speaker's chosen delivery tone.
void mano_session_submit_chat(mano_session_t *session, const char *text,
                              size_t text_size, mano_tts_tone_t tone);

void mano_session_submit_move(mano_session_t *session, int scene);
void mano_session_submit_stand(mano_session_t *session, uint32_t target);
void mano_session_submit_expression(mano_session_t *session, uint32_t index);
void mano_session_submit_teleport(mano_session_t *session, uint32_t target);
void mano_session_submit_preset(mano_session_t *session, size_t index);

/// @return True once an admin login has succeeded on this machine.
bool mano_session_admin_available(const mano_session_t *session);

void mano_session_submit_admin_login(mano_session_t *session,
                                     const char *password,
                                     size_t password_size);

void mano_session_submit_kick(mano_session_t *session, uint32_t target);

/// @return True when a complete PCM clip of `utterance` is retained locally.
bool mano_session_history_voice_available(const mano_session_t *session,
                                          uint32_t utterance);

void mano_session_play_history_voice(mano_session_t *session,
                                     uint32_t utterance);

void mano_session_stop_history_voice(mano_session_t *session);
bool mano_session_history_voice_playing(const mano_session_t *session);

/// @return Borrowed path of a prepared item image, or an allocated copy on
/// success that the caller frees; NULL when absent.
mano_text_result_t
mano_session_item_image_path(const mano_session_t *session,
                             const uint8_t hash[MANO_ITEM_HASH_SIZE]);

/// Sends one raw protocol message to the room.
mano_status_t mano_session_client_send(mano_session_t *session, uint32_t type,
                                       const void *data, size_t size);

/// @return True when the room has computer players enabled.
bool mano_session_bots_enabled(const mano_session_t *session);

/// @return True when the room supplies its own role list.
bool mano_session_uses_host_roles(const mano_session_t *session);

void mano_session_send_bot_list_request(mano_session_t *session);
void mano_session_send_bot_add(mano_session_t *session, uint32_t role_id);

void mano_session_send_bot_history_request(
    mano_session_t *session, const mano_play_bot_history_ref_t *request);

void mano_session_set_bot_offer_pending(mano_session_t *session,
                                        uint32_t role_id);

/// @return True when this session can administer room scripts.
bool mano_session_script_available(const mano_session_t *session);

/// Writes this machine's own script library names into `out`.
void mano_session_script_library(const mano_session_t *session,
                                 mano_play_text_list_t *out);

/// Writes the room's added scripts into `out`.
void mano_session_script_added(const mano_session_t *session,
                               mano_play_script_entry_list_t *out);

/// Writes the scene names scripts may teleport to into `out`.
void mano_session_script_teleport_scenes(const mano_session_t *session,
                                         mano_play_text_list_t *out);

bool mano_session_script_playing(const mano_session_t *session);

mano_text_result_t
mano_session_script_playing_name(const mano_session_t *session);

void mano_session_submit_script_add(mano_session_t *session, const char *name,
                                    size_t name_size);

void mano_session_submit_script_remove(mano_session_t *session,
                                       const char *name, size_t name_size);

void mano_session_submit_script_play(mano_session_t *session, const char *name,
                                     size_t name_size, bool has_teleport_scene,
                                     int teleport_scene);

void mano_session_submit_script_stop(mano_session_t *session);

uint64_t mano_session_script_feedback_generation(const mano_session_t *session);

mano_text_result_t
mano_session_script_feedback_text(const mano_session_t *session);

/// @return True when this player may use room items.
bool mano_session_can_use_items(const mano_session_t *session);

void mano_session_submit_item_action(mano_session_t *session,
                                     mano_item_action_kind_t kind,
                                     uint32_t item, uint32_t target);

void mano_session_submit_item_create(mano_session_t *session,
                                     const mano_item_definition_t *entry);

void mano_session_submit_item_update(mano_session_t *session,
                                     const mano_item_definition_t *entry);

void mano_session_submit_item_delete(mano_session_t *session, uint32_t id);

void mano_session_submit_item_image(mano_session_t *session,
                                    const char *source_path,
                                    size_t source_path_size);

mano_item_image_upload_t
mano_session_item_image_result(const mano_session_t *session);

bool mano_session_item_sync_pending(const mano_session_t *session);
bool mano_session_item_image_pending(const mano_session_t *session);

mano_item_admin_result_t
mano_session_item_result(const mano_session_t *session);

uint64_t mano_session_item_feedback_generation(const mano_session_t *session);

mano_text_result_t
mano_session_item_feedback_text(const mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_H
