#ifndef MANO_GAME_ASSETS_VOICE_H
#define MANO_GAME_ASSETS_VOICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/assets/voice_types.h"

/// Synthesizes utterances on a background thread. The handle is opaque; its
/// own functions allocate, mutate and release it.
typedef struct mano_asset_voice mano_asset_voice_t;

/// Creates an idle voice runtime.
/// @return The new handle, or NULL on allocation failure.
mano_asset_voice_t *mano_asset_voice_create(void);

/// Cancels loading, stops the workers, joins them and releases the handle.
/// NULL is a no-op.
void mano_asset_voice_destroy(mano_asset_voice_t *voice);

/// Starts the pipeline; `translation` enables the translation stage. Does
/// nothing once loading has started or has been stopped.
/// @param voice Handle to start.
/// @param translation Whether translation is enabled.
/// @param backend Provider credentials and online flags; copied.
/// @return True when the workers started, false on allocation or thread error.
bool mano_asset_voice_start(mano_asset_voice_t *voice, bool translation,
                            const mano_asset_voice_backend_t *backend);

/// Cancels loading and stops synthesizing. The threads stay alive until they
/// notice, so destroying the object still waits for them.
void mano_asset_voice_stop(mano_asset_voice_t *voice);

mano_asset_voice_state_t
mano_asset_voice_state(const mano_asset_voice_t *voice);

mano_asset_voice_phase_t
mano_asset_voice_phase(const mano_asset_voice_t *voice);

/// Enqueues an utterance and returns the id the queue assigned; zero when
/// nothing was queued, which is also the id a recording stores for a text that
/// was never synthesized. A `target_language` translates the text with its
/// glossary `terms` first; `tone` only reaches an online model that accepts a
/// delivery prompt.
uint32_t
mano_asset_voice_enqueue(mano_asset_voice_t *voice,
                         const mano_asset_voice_submission_t *submission);

/// Queues the online clone registration of `speaker_path` before anyone
/// speaks; Fish skips sample preparation. Utterances always go first.
void mano_asset_voice_prepare(mano_asset_voice_t *voice, const char *path,
                              size_t path_size);

/// @return Clone registrations still queued or running.
size_t mano_asset_voice_prepare_pending(const mano_asset_voice_t *voice);

/// @return Whether sample preparation is unnecessary or settled.
bool mano_asset_voice_prepared(const mano_asset_voice_t *voice,
                               const char *path, size_t path_size);

/// @return Why the last clone failed, in the service's own words; the text is
/// borrowed from the voice handle.
const char *mano_asset_voice_failure(const mano_asset_voice_t *voice);

/// @return How many samples failed to prepare since this object was created.
size_t mano_asset_voice_failure_count(const mano_asset_voice_t *voice);

/// Takes the next streamed piece of an utterance the worker produced.
/// @param out Receives the chunk, whose `samples` the caller releases with
/// `mano_asset_voice_chunk_destroy`.
/// @return True when a chunk was taken.
bool mano_asset_voice_poll(mano_asset_voice_t *voice,
                           mano_asset_voice_chunk_t *out);

/// Releases the sample block of `chunk` and zeroes it.
void mano_asset_voice_chunk_destroy(mano_asset_voice_chunk_t *chunk);

/// Takes the next stage change the worker reported, if any.
bool mano_asset_voice_poll_status(mano_asset_voice_t *voice,
                                  mano_asset_voice_status_event_t *out);

#endif // MANO_GAME_ASSETS_VOICE_H
