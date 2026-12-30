#ifndef MANO_ENGINE_VIDEO_WINDOWS_ENCODER_H
#define MANO_ENGINE_VIDEO_WINDOWS_ENCODER_H

#include "manotete/engine/video/platform_encoder.h"

/// The Media Foundation platform writer, defined in `windows_encoder.c`. The
/// state it allocates is private to that file; the shared `encoder.c` reaches
/// it only through these function pointers.
extern const mano_platform_encoder_ops_t mano_windows_ops;

#endif // MANO_ENGINE_VIDEO_WINDOWS_ENCODER_H
