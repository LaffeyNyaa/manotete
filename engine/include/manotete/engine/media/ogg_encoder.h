#ifndef MANO_ENGINE_MEDIA_OGG_ENCODER_H
#define MANO_ENGINE_MEDIA_OGG_ENCODER_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/byte_buffer.h"
#include "manotete/engine/media/stereo_clip.h"

/// The writing half of the OGG codec: it brings up one stereo VBR encode,
/// feeds a clip through it and appends the pages it produces, releasing the
/// codec objects in the reverse order they came up. The handle is opaque.
typedef struct mano_ogg_encoder mano_ogg_encoder_t;

/// Brings up a stereo VBR encoder for `sample_rate`.
/// @param sample_rate Samples per second of the clip to encode; must be
/// positive.
/// @param serial Ogg stream serial number recorded in the page headers.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_ogg_encoder_destroy`.
/// @return OK, ERR_INVALID for a non-positive rate or NULL `out`, ERR_ALLOC,
/// or ERR_STATE when the codec refuses to configure.
mano_status_t mano_ogg_encoder_create(int sample_rate, unsigned int serial,
                                      mano_ogg_encoder_t **out);

/// Releases the codec objects and `encoder`; NULL is a no-op.
void mano_ogg_encoder_destroy(mano_ogg_encoder_t *encoder);

/// Emits the identification, comment and setup packets as leading pages.
/// @param output Byte sink the pages are appended to; zero-initialize it
/// before the first call and release `output->data` with `free` afterwards.
/// @return OK, ERR_INVALID for NULL arguments, ERR_ALLOC, or ERR_STATE when
/// the codec refuses.
mano_status_t mano_ogg_encoder_write_headers(mano_ogg_encoder_t *encoder,
                                             mano_byte_buffer_t *output);

/// Feeds the whole clip through the analyser, emitting pages as they fill.
/// @param source Borrowed stereo clip to encode.
/// @param output Byte sink the pages are appended to.
/// @return OK, ERR_INVALID for NULL arguments, ERR_ALLOC, or ERR_STATE.
mano_status_t mano_ogg_encoder_write_pcm(mano_ogg_encoder_t *encoder,
                                         const mano_stereo_clip_t *source,
                                         mano_byte_buffer_t *output);

/// Closes the analyser and emits the trailing pages.
/// @return OK, ERR_INVALID for NULL arguments, ERR_ALLOC, or ERR_STATE.
mano_status_t mano_ogg_encoder_finish(mano_ogg_encoder_t *encoder,
                                      mano_byte_buffer_t *output);

/// Encodes a whole stereo clip and writes the OGG file to `path`.
/// @param path Borrowed destination path.
/// @param path_size Byte count of `path`.
/// @param source Borrowed stereo clip to encode.
/// @param serial Ogg stream serial number recorded in the page headers.
/// @return OK, ERR_INVALID for empty or invalid input, the encoder's status,
/// or the write's status.
mano_status_t mano_ogg_encoder_encode_file(const char *path, size_t path_size,
                                           const mano_stereo_clip_t *source,
                                           unsigned int serial);

/// Encodes a whole mono clip as an interleaved-stereo OGG file, mirroring the
/// mono samples into both channels.
/// @param path Borrowed destination path.
/// @param path_size Byte count of `path`.
/// @param source Borrowed mono samples; must hold samples at a positive rate.
/// @param serial Ogg stream serial number recorded in the page headers.
/// @return OK, ERR_INVALID for empty or invalid input, ERR_ALLOC, or the
/// status of `mano_ogg_encoder_encode_file`.
mano_status_t mano_ogg_encoder_encode_mono_file(const char *path,
                                                size_t path_size,
                                                const mano_mono_pcm_t *source,
                                                unsigned int serial);

#endif // MANO_ENGINE_MEDIA_OGG_ENCODER_H
