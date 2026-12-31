#ifndef MANO_GAME_RECORDING_PLAYBACK_TIMELINE_H
#define MANO_GAME_RECORDING_PLAYBACK_TIMELINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/playback_decode.h"
#include "manotete/game/recording/replay_state_types.h"

/// Schedules the recorded voices of one timeline: it decodes ahead of the
/// playhead on the worker pool, keeps finished clips until their recorded
/// start, and starts them on the main thread.
typedef struct mano_playback_timeline mano_playback_timeline_t;

/// Creates a timeline; `workers`, `sink` and `owner` must outlive it.
mano_playback_timeline_t *mano_playback_timeline_create(
    mano_task_pool_t *workers, mano_audio_t *audio, const char *directory,
    size_t directory_size, mano_voice_decode_sink_t *sink, const void *owner);

/// Releases the timeline; NULL is a no-op.
void mano_playback_timeline_destroy(mano_playback_timeline_t *timeline);

/// Hands over the loaded recording; voices follow the stored start times.
void mano_playback_timeline_attach(mano_playback_timeline_t *timeline,
                                   const mano_replay_source_t *source);

/// Preloads and starts the voices the playhead reached.
void mano_playback_timeline_update(mano_playback_timeline_t *timeline,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms);

/// Decodes the voices that will start within the preload window of `time_ms`
/// without starting any of them, so a gated replay can wait for its first
/// lines to become playable before the playhead moves.
void mano_playback_timeline_prepare(mano_playback_timeline_t *timeline,
                                    const mano_play_room_t *room,
                                    uint64_t time_ms);

/// @return True while a prepare, seek or decode still waits for a voice clip.
bool mano_playback_timeline_preparing(const mano_playback_timeline_t *timeline);

/// Starts voices still sounding at a seek target and schedules the rest.
void mano_playback_timeline_resume(mano_playback_timeline_t *timeline,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms, const size_t *voices,
                                   size_t voice_count);

/// Consumes one finished decode that belongs to the timeline.
void mano_playback_timeline_accept(mano_playback_timeline_t *timeline,
                                   const mano_voice_decode_result_t *result,
                                   const mano_play_room_t *room,
                                   uint64_t time_ms);

/// Discards every schedule a seek or a stop invalidated.
void mano_playback_timeline_stop(mano_playback_timeline_t *timeline);

/// True while a seek still waits for a clip it must start.
bool mano_playback_timeline_busy(const mano_playback_timeline_t *timeline);

/// True while the playhead is inside a voice's recorded window.
bool mano_playback_timeline_active(const mano_playback_timeline_t *timeline,
                                   uint64_t time_ms);

#endif // MANO_GAME_RECORDING_PLAYBACK_TIMELINE_H
