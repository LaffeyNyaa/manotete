#ifndef MANO_GAME_NET_SERVER_VOICE_H
#define MANO_GAME_NET_SERVER_VOICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_state.h"

/// Queues synthesis of one utterance for a speaker, returning its id or 0 on
/// refusal (cooldown, blocked text or voice unavailable).
uint32_t mano_server_synthesize(mano_server_state_t *state, uint32_t speaker,
                                int32_t scene, const char *text,
                                size_t text_size, uint8_t tone);

/// Starts streaming a recorded preset voice: the file decodes on a worker
/// and the room then paces its PCM through the ordinary voice path.
void mano_server_start_preset_voice(mano_server_state_t *state,
                                    uint32_t speaker, bool has_scene,
                                    int32_t scene, uint32_t utterance,
                                    const char *path);

/// @return The next reserved utterance id for a preset voice, or 0 when the
/// room is unavailable.
uint32_t mano_server_next_preset_utterance(mano_server_state_t *state);

/// Cancels any preset voice still streaming for `speaker`.
void mano_server_cancel_preset_voice(mano_server_state_t *state,
                                     uint32_t speaker);

/// Sends the next paced chunks of all preset voices.
void mano_server_update_preset_voices(mano_server_state_t *state);

/// Publishes a voice stream record so waiting bots know when audio drained.
void mano_server_voice_stream_publish(mano_server_state_t *state,
                                      uint32_t utterance, uint32_t speaker,
                                      bool has_scene, int32_t scene,
                                      uint32_t frame_count,
                                      uint32_t sample_rate, bool last);

/// Resolves when `utterance` has fully drained from the room's audio, writing
/// its finish tick including the tail margin into `out`.
/// @return True once finished, false while still playing.
bool mano_server_voice_stream_finished_at(const mano_server_data_t *data,
                                          uint32_t utterance, uint64_t *out);

/// Forgets every tracked voice stream spoken by `speaker`.
void mano_server_voice_forget_speaker(mano_server_data_t *data,
                                      uint32_t speaker);

/// Advances the global music playlist, probing track lengths when needed.
void mano_server_music_update(mano_server_state_t *state);

/// Starts the room's global music sequence.
void mano_server_music_start(mano_server_state_t *state);

/// Pauses the background music for a script playback, remembering the
/// ordinal to resume in `playback.resume_music`.
void mano_server_music_pause_for_script(mano_server_state_t *state);

/// Resumes the background music at `index` after a script playback ends.
void mano_server_music_resume(mano_server_state_t *state, uint32_t index);

/// Broadcasts the global music index to all peers.
void mano_server_music_publish(mano_server_state_t *state);

/// Archives the current global playlist in `out`.
void mano_server_music_playlist(const mano_server_data_t *data, uint32_t *out,
                                size_t capacity, size_t *out_count);

#endif // MANO_GAME_NET_SERVER_VOICE_H
