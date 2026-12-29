#ifndef MANO_INFERENCE_GPU_VRAM_H
#define MANO_INFERENCE_GPU_VRAM_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/inference/gpu/vram_types.h"

/// Device bytes kept for the renderer and never claimed by inference: the game
/// draws at the same time the model runs, so a plan that used every free byte
/// would make the next frame fail.
#define MANO_VRAM_RESERVE_BYTES (256U * 1024U * 1024U)

/// Queries the video memory of the fastest dedicated adapter.
/// @param usage Receives the adapter's free and total bytes.
/// @return True when a dedicated adapter reported its memory, false when none
/// is available.
bool mano_vram_probe(mano_vram_t *usage);

/// @param usage Memory the probe reported.
/// @return Usable bytes after subtracting the renderer reserve; zero when the
/// reserve covers the whole adapter.
size_t mano_vram_usable(mano_vram_t usage);

#endif // MANO_INFERENCE_GPU_VRAM_H
