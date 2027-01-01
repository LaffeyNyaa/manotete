#ifndef MANO_GAME_NET_SERVER_BOTS_SPEECH_H
#define MANO_GAME_NET_SERVER_BOTS_SPEECH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_bots.h"

/// Validates and clips one candidate utterance for `bot`.
/// @return Owned spoken text, or NULL when it is invalid or empty.
char *mano_bot_speakable_text(const char *wanted, size_t wanted_size,
                              const mano_server_bot_t *bot);

/// @return OK when `bot` can speak synthesized voice in the room.
mano_status_t mano_bot_speech_synthesized(const mano_server_bot_t *bot,
                                          const mano_server_data_t *data);

/// Resolves `bot`'s outstanding voice waits against `data`'s streams.
void mano_bot_resolve_voice_waits(mano_server_bot_t *bot,
                                  const mano_server_data_t *data);

/// Advances `bot`'s voice waits and deferred room move.
void mano_bot_speech_update(mano_server_bots_t *controller,
                            mano_server_bot_t *bot);

/// Records a chat line for every bot that can hear it.
void mano_bot_hear_chat(mano_server_state_t *state,
                        const mano_chat_source_t *source,
                        const char *speaker_name, size_t speaker_name_size,
                        const char *text, size_t text_size, uint32_t utterance);

/// Records an administration broadcast for every bot in the room.
void mano_bot_hear_broadcast(mano_server_state_t *state, const char *text,
                             size_t text_size);

/// Records one script line for every bot in the room.
void mano_bot_hear_script_line(mano_server_state_t *state, const char *name,
                               size_t name_size, const char *text,
                               size_t text_size);

/// Records one player's scene change for bots in the source or destination.
void mano_bot_observe_move(mano_server_state_t *state, uint32_t mover_id,
                           const char *mover_name, size_t mover_name_size,
                           int32_t from_scene, int32_t to_scene);

/// Records one player joining the room.
void mano_bot_observe_join(mano_server_state_t *state, const char *name,
                           size_t name_size, uint32_t exclude_id);

/// Records one player leaving the room.
void mano_bot_observe_leave(mano_server_state_t *state, const char *name,
                            size_t name_size, uint32_t exclude_id);

/// Moves `bot` to an adjacent scene and broadcasts the change.
void mano_bot_move(mano_server_bots_t *controller, mano_server_bot_t *bot,
                   int32_t scene);

/// Sets `bot`'s expression index and broadcasts the change.
void mano_bot_set_expression(mano_server_bots_t *controller,
                             mano_server_bot_t *bot, uint32_t index);

/// Publishes one bot utterance to the room and its listeners.
mano_bot_speak_outcome_t mano_bot_speak(mano_server_bots_t *controller,
                                        mano_server_bot_t *bot,
                                        const char *text, size_t text_size,
                                        uint32_t *published, bool has_preset,
                                        size_t preset_index);

#endif // MANO_GAME_NET_SERVER_BOTS_SPEECH_H
