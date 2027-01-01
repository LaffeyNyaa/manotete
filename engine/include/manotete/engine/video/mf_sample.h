#ifndef MANO_ENGINE_VIDEO_MF_SAMPLE_H
#define MANO_ENGINE_VIDEO_MF_SAMPLE_H

#if defined(_WIN32)

#include <stdbool.h>

#include <mfidl.h>
#include <mfreadwrite.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/mf_sample_types.h"

/// One locked Media Foundation buffer and the timed sample written from it.
/// The handle owns both COM objects and releases them on destroy.
typedef struct mano_mf_sample mano_mf_sample_t;

/// @return A handle owning no buffer yet, or NULL when it cannot be allocated.
mano_mf_sample_t *mano_mf_sample_create(void);

/// Releases the owned sample and buffer and the handle; NULL is a no-op.
void mano_mf_sample_destroy(mano_mf_sample_t *sample);

/// Allocates and locks `byte_count` bytes, returning them in `data`.
/// @param sample Handle that owns the buffer.
/// @param byte_count Number of bytes to allocate.
/// @param data Receives the locked buffer pointer on success.
/// @return OK, or ERR_IO when the buffer cannot be locked or is too small.
mano_status_t mano_mf_sample_lock(mano_mf_sample_t *sample, DWORD byte_count,
                                  BYTE **data);

/// Unlocks the buffer, wraps it in a timed sample and writes it to `writer`'s
/// `request->stream`.
/// @param sample Handle that holds the locked buffer.
/// @param writer Sink writer that receives the sample.
/// @param request Stream index, valid byte length and presentation timing.
/// @return OK, or ERR_IO when the sample cannot be written.
mano_status_t mano_mf_sample_write(mano_mf_sample_t *sample,
                                   IMFSinkWriter *writer,
                                   const mano_mf_sample_request_t *request);

#endif

#endif // MANO_ENGINE_VIDEO_MF_SAMPLE_H
