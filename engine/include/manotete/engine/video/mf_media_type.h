#ifndef MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_H
#define MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_H

#if defined(_WIN32)

#include <stdbool.h>

#include <mfidl.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/mf_media_type_types.h"

/// Builds the input and output media types the Media Foundation sink writer
/// needs for H.264 video and AAC audio. The handle owns one COM media type and
/// releases it on destroy.
typedef struct mano_mf_media_type mano_mf_media_type_t;

/// @return A handle owning no type yet, or NULL when it cannot be allocated.
mano_mf_media_type_t *mano_mf_media_type_create(void);

/// Releases the owned media type and the handle; NULL is a no-op.
void mano_mf_media_type_destroy(mano_mf_media_type_t *media_type);

/// Creates a video output type for `subtype` at the given geometry.
/// @return OK, or ERR_IO when the type cannot be created.
mano_status_t mano_mf_media_type_create_video(mano_mf_media_type_t *media_type,
                                              const GUID *subtype,
                                              mano_mf_video_mode_t mode);

/// Creates the RGB32 input type with the frame stride the sink writer reads.
/// @return OK, or ERR_IO when the type cannot be created.
mano_status_t
mano_mf_media_type_create_video_input(mano_mf_media_type_t *media_type,
                                      mano_mf_video_mode_t mode);

/// Creates the AAC output type: 48 kHz stereo, 16 kHz average rate.
/// @return OK, or ERR_IO when the type cannot be created.
mano_status_t
mano_mf_media_type_create_audio_output(mano_mf_media_type_t *media_type);

/// Creates the 48 kHz stereo 16-bit PCM input type.
/// @return OK, or ERR_IO when the type cannot be created.
mano_status_t
mano_mf_media_type_create_audio_input(mano_mf_media_type_t *media_type);

/// Sets one `UINT32` attribute on the owned type.
/// @return OK, ERR_INVALID when no type exists yet, or ERR_IO when the
/// attribute is rejected.
mano_status_t mano_mf_media_type_set_uint32(mano_mf_media_type_t *media_type,
                                            const GUID *key, UINT32 value);

/// @return The borrowed COM type, or NULL before one is created; the handle
/// keeps ownership.
IMFMediaType *mano_mf_media_type_get(const mano_mf_media_type_t *media_type);

#endif

#endif // MANO_ENGINE_VIDEO_MF_MEDIA_TYPE_H
