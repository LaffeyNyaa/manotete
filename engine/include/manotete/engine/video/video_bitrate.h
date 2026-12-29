#ifndef MANO_ENGINE_VIDEO_VIDEO_BITRATE_H
#define MANO_ENGINE_VIDEO_VIDEO_BITRATE_H

#include <stdint.h>

#include "manotete/engine/video/video_bitrate_types.h"

enum { MANO_MIN_BITRATE = 2000000, MANO_MAX_BITRATE = 40000000 };

/// Target H.264 bitrate: a tenth of the raw pixel rate, kept inside the range
/// the platform encoders accept at every offered export resolution.
/// @param profile Pixel dimensions and frame rate of the export.
/// @return Bits per second the encoder configures.
uint32_t mano_bitrate(mano_profile_t profile);

#endif // MANO_ENGINE_VIDEO_VIDEO_BITRATE_H
