#ifndef MANO_GAME_RECORDING_PLAYBACK_DECODE_H
#define MANO_GAME_RECORDING_PLAYBACK_DECODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/recording/playback_decode_types.h"
#include "manotete/game/recording/voice_clip_cache.h"

/// Where voice decode workers deposit finished clips and the main thread
/// collects them. The handle owns a bounded clip cache and a mutex.
typedef struct mano_voice_decode_sink mano_voice_decode_sink_t;

/// Creates a sink and its clip cache; NULL on allocation failure.
mano_voice_decode_sink_t *mano_voice_decode_sink_create(void);

/// Releases the sink, every queued result and the clip cache; NULL is a no-op.
void mano_voice_decode_sink_destroy(mano_voice_decode_sink_t *sink);

/// @return Borrowed clip cache owned by `sink`.
mano_voice_clip_cache_t *
mano_voice_decode_sink_cache(const mano_voice_decode_sink_t *sink);

/// Queues one decode on `workers`; false when the pool cannot queue it.
bool mano_playback_decode_submit(mano_voice_decode_sink_t *sink,
                                 const mano_task_pool_t *workers, size_t event,
                                 uint64_t epoch, const char *path,
                                 size_t path_size, bool for_seek,
                                 uint64_t offset_ms, bool history,
                                 uint32_t utterance);

/// Removes every finished decode from `sink` at once, replacing `out`.
void mano_playback_decode_take_results(const mano_voice_decode_sink_t *sink,
                                       mano_voice_decode_result_list_t *out);

/// Puts decodes the caller did not consume back into `sink`.
void mano_playback_decode_append_results(
    mano_voice_decode_sink_t *sink,
    const mano_voice_decode_result_list_t *results);

/// Releases every result in `list` and its item block; NULL is a no-op.
void mano_voice_decode_result_list_destroy(
    mano_voice_decode_result_list_t *list);

#endif // MANO_GAME_RECORDING_PLAYBACK_DECODE_H
