#ifndef MANO_GAME_RECORDING_PLAYBACK_AUDIO_H
#define MANO_GAME_RECORDING_PLAYBACK_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/replay_state_types.h"

/// The voice track of one replay: it decodes recorded utterances ahead of their
/// recorded start, keeps a bounded cache of clips so a seek does not decode the
/// same file again, and starts them on the main thread.
typedef struct mano_playback_audio mano_playback_audio_t;

/// Creates the audio track; `workers` must outlive it, `audio` may be NULL to
/// disable voice output while decoding and scheduling still work.
mano_playback_audio_t *mano_playback_audio_create(mano_task_pool_t *workers,
                                                  mano_audio_t *audio,
                                                  const char *directory,
                                                  size_t directory_size);

/// Releases the track and stops the voices it started; NULL is a no-op.
void mano_playback_audio_destroy(mano_playback_audio_t *audio);

/// Hands over the loaded recording; voices follow the stored start times.
void mano_playback_audio_attach(mano_playback_audio_t *audio,
                                const mano_replay_source_t *source);

/// Collects finished decodes and starts voices the playhead reached.
void mano_playback_audio_update(mano_playback_audio_t *audio,
                                const mano_play_room_t *room, uint64_t time_ms);

/// Decodes the voices due within the preload window from `time_ms` without
/// starting any of them, and collects finished decodes into the ready cache.
void mano_playback_audio_prepare(mano_playback_audio_t *audio,
                                 const mano_play_room_t *room,
                                 uint64_t time_ms);

/// True while a prepared clip is still decoding.
bool mano_playback_audio_preparing(const mano_playback_audio_t *audio);

/// Starts voices still sounding at a seek target and schedules the rest.
void mano_playback_audio_resume(mano_playback_audio_t *audio,
                                const mano_play_room_t *room, uint64_t time_ms,
                                const size_t *voices, size_t voice_count);

/// Discards every schedule and stops the audible voices this track started.
void mano_playback_audio_stop(mano_playback_audio_t *audio);

/// True while a seek still waits for a clip it must start.
bool mano_playback_audio_busy(const mano_playback_audio_t *audio);

/// True while the playhead is inside a voice's recorded window.
bool mano_playback_audio_active(const mano_playback_audio_t *audio,
                                uint64_t time_ms);

/// Whether one recorded utterance of a history line exists in the package.
bool mano_playback_audio_history_available(const mano_playback_audio_t *audio,
                                           uint32_t utterance);

/// Decodes the utterance on the worker pool as needed and sounds it centered
/// and dry, replacing any history utterance already playing.
void mano_playback_audio_play_history(mano_playback_audio_t *audio,
                                      uint32_t utterance);

/// Stops the history utterance without touching the timeline's voices.
void mano_playback_audio_stop_history(mano_playback_audio_t *audio);

/// True while a history utterance sounds or waits for its decode.
bool mano_playback_audio_history_playing(const mano_playback_audio_t *audio);

/// Collects history decodes when the timeline is not pumping them, then
/// advances the utterance.
void mano_playback_audio_pump_history(mano_playback_audio_t *audio,
                                      uint64_t now_ms);

#endif // MANO_GAME_RECORDING_PLAYBACK_AUDIO_H
