#ifndef MANO_GAME_VIDEO_ENCODER_WORKER_H
#define MANO_GAME_VIDEO_ENCODER_WORKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/encoder_types.h"
#include "manotete/game/video/encoder_worker_types.h"

/// Encodes on its own thread; the bounded queue applies back-pressure instead
/// of dropping frames, which would desync the fixed-frame-rate preview.
typedef struct mano_video_encoder_worker mano_video_encoder_worker_t;

/// Creates a stopped worker; release it with
/// `mano_video_encoder_worker_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_encoder_worker_t *mano_video_encoder_worker_create(void);

/// Releases the worker, cancelling and joining its thread first; NULL is a
/// no-op.
void mano_video_encoder_worker_destroy(mano_video_encoder_worker_t *worker);

/// Opens the encoder and starts the worker thread. `settings` is borrowed for
/// the call only; the worker copies the paths it needs.
/// @return True when the worker started.
bool mano_video_encoder_worker_start(
    mano_video_encoder_worker_t *worker,
    const mano_video_encode_settings_t *settings);

/// @return True while the queue has room for another frame.
bool mano_video_encoder_worker_can_push(
    const mano_video_encoder_worker_t *worker);

/// Queues one tightly packed top-left RGBA8 frame of `size` bytes, transferring
/// ownership of `rgba` to the worker.
/// @return True when the frame was queued; false leaves `rgba` owned by the
/// caller.
bool mano_video_encoder_worker_push(mano_video_encoder_worker_t *worker,
                                    const uint8_t *rgba, size_t size);

/// Stops capturing; the worker drains the queue, writes the remaining audio
/// and finishes the file.
void mano_video_encoder_worker_finish(mano_video_encoder_worker_t *worker);

/// Stops the worker and removes the partial output; joins the thread.
void mano_video_encoder_worker_cancel(mano_video_encoder_worker_t *worker);

/// @return True once the worker left its loop, successfully or not.
bool mano_video_encoder_worker_finished(
    const mano_video_encoder_worker_t *worker);

bool mano_video_encoder_worker_failed(
    const mano_video_encoder_worker_t *worker);

bool mano_video_encoder_worker_unsupported(
    const mano_video_encoder_worker_t *worker);

/// Valid once `finished` is true.
mano_encoder_failure_t
mano_video_encoder_worker_error(const mano_video_encoder_worker_t *worker);

/// @return Number of frames encoded so far.
size_t
mano_video_encoder_worker_encoded(const mano_video_encoder_worker_t *worker);

#endif // MANO_GAME_VIDEO_ENCODER_WORKER_H
