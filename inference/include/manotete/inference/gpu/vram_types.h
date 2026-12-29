#ifndef MANO_INFERENCE_GPU_VRAM_TYPES_H
#define MANO_INFERENCE_GPU_VRAM_TYPES_H

#include <stddef.h>

/// Free and total bytes of the adapter inference runs on.
typedef struct mano_vram {
    size_t free_bytes;
    size_t total_bytes;
} mano_vram_t;

#endif // MANO_INFERENCE_GPU_VRAM_TYPES_H
