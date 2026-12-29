#ifndef MANO_GAME_RECORDING_PLAYBACK_HISTORY_H
#define MANO_GAME_RECORDING_PLAYBACK_HISTORY_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/recording/playback_decode.h"
#include "manotete/game/recording/replay_state_types.h"

/// One history utterance of a replay: it decodes the recorded clip on the
/// worker pool and sounds it centered and dry, owning a separate audio owner
/// token from the timeline.
typedef struct mano_playback_history mano_playback_history_t;

/// Creates a history voice player; `workers` and `audio` must outlive it.
mano_playback_history_t *
mano_playback_history_create(mano_task_pool_t *workers, mano_audio_t *audio,
                             const char *directory, size_t directory_size,
                             mano_voice_decode_sink_t *sink);

/// Releases the player and stops its voices; NULL is a no-op.
void mano_playback_history_destroy(mano_playback_history_t *history);

/// Indexes the recorded voice of every utterance in the loaded recording.
void mano_playback_history_attach(mano_playback_history_t *history,
                                  const mano_replay_source_t *source);

/// Whether one recorded utterance exists in the package.
bool mano_playback_history_available(const mano_playback_history_t *history,
                                     uint32_t utterance);

/// Decodes the utterance as needed, replacing any history utterance already
/// playing.
void mano_playback_history_play(mano_playback_history_t *history,
                                uint32_t utterance);

/// Stops the history utterance without touching the timeline's voices.
void mano_playback_history_stop(mano_playback_history_t *history);

/// True while a history utterance sounds or waits for its decode.
bool mano_playback_history_playing(const mano_playback_history_t *history);

/// Consumes one finished decode that belongs to the history panel.
void mano_playback_history_accept(mano_playback_history_t *history,
                                  const mano_voice_decode_result_t *result);

/// Clears the utterance once its clip ends.
void mano_playback_history_advance(mano_playback_history_t *history,
                                   uint64_t now_ms);

#endif // MANO_GAME_RECORDING_PLAYBACK_HISTORY_H
