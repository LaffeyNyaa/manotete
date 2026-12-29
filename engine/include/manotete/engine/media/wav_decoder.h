#ifndef MANO_ENGINE_MEDIA_WAV_DECODER_H
#define MANO_ENGINE_MEDIA_WAV_DECODER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/clip.h"

/// Decodes a whole WAV blob into mono floats by averaging every channel of
/// each frame, so the caller divides by nothing.
/// @param bytes Borrowed whole WAV file contents.
/// @param size Byte count of `bytes`.
/// @param out Receives the decoded mono clip at the WAV's own rate; the caller
/// owns it and must release it with `mano_clip_destroy`.
/// @return OK, ERR_INVALID for invalid arguments, ERR_PARSE when the blob is
/// not a WAV this decoder accepts, ERR_ALLOC, or ERR_RANGE.
mano_status_t mano_wav_decoder_decode(const uint8_t *bytes, size_t size,
                                      mano_clip_t **out);

#endif // MANO_ENGINE_MEDIA_WAV_DECODER_H
