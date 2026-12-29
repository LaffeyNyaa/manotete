#ifndef MANO_ENGINE_MEDIA_WAV_H
#define MANO_ENGINE_MEDIA_WAV_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Encodes mono float samples as a 16-bit PCM WAV: a 44-byte header followed
/// by clipped little-endian samples.
/// @param samples Borrowed mono samples on the -1..1 scale; clamped to that
/// range.
/// @param sample_count Number of samples.
/// @param sample_rate Sample rate recorded in the header.
/// @return OK and the encoded bytes, which the caller frees; ERR_INVALID for
/// NULL samples, ERR_RANGE when the data size overflows, or ERR_ALLOC.
mano_bytes_result_t mano_wav_encode_mono16(const float *samples,
                                           size_t sample_count,
                                           int sample_rate);

#endif // MANO_ENGINE_MEDIA_WAV_H
