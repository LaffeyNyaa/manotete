#ifndef MANO_ENGINE_VIDEO_ANDROID_ENCODER_H
#define MANO_ENGINE_VIDEO_ANDROID_ENCODER_H

#include "manotete/engine/video/platform_encoder.h"

/// The MediaCodec platform writer, defined in `android_encoder.c`. The state
/// it allocates is private to that file; the shared `encoder.c` reaches it
/// only through these function pointers.
extern const mano_platform_encoder_ops_t mano_android_ops;

#endif // MANO_ENGINE_VIDEO_ANDROID_ENCODER_H
