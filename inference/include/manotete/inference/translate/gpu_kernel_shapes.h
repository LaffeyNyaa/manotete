#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

namespace manotete::inference::translate {
/// The stage results `begin`, `layer` and `end` return: continue on the device,
/// hand the stage back to the host, or report a failure.
inline constexpr int ok = 0;

inline constexpr int fallback = 1;
inline constexpr int error = -1;

/// @param count Number of elements a flat kernel covers.
/// @return The workgroup count needed for `count` elements.
std::uint32_t groups(std::uint32_t count);

/// @param model Model dimensions the key and value caches use.
/// @return Device bytes one layer's key or value cache takes.
std::size_t kv_cache_bytes(const model_view &model);

/// Packed so a norm launch cannot trade its row count or width for the
/// epsilon or the source offset feeding the same kernel.
struct norm_launch {
    std::uint32_t rows;
    std::uint32_t dim;
    float eps;
    std::uint32_t src_off;
};

/// Packed so the three extents of a GEMM stay in their own slots.
struct matmul_shape {
    std::uint32_t rows;
    std::uint32_t in_dim;
    std::uint32_t out_dim;
};

/// Packed so a head kernel can never mistake the row count, the head width
/// or the head count for one another.
struct head_geometry {
    std::uint32_t rows;
    std::uint32_t head_dim;
    std::uint32_t heads;
};

/// Packed so an elementwise kernel's write target and element count cannot be
/// exchanged with each other.
struct elementwise_write {
    gpu::buffer_id out;
    std::uint32_t count;
};

/// The buffers the projection half hands the mix half: the normalised query
/// and key the gather reads, and the rotated key and value to append.
struct attention_projection {
    gpu::buffer_id qn = 0;
    gpu::buffer_id kn = 0;
    gpu::buffer_id v = 0;
};

/// Packed so the layer a mix stage touches cannot be taken for its row count.
struct mix_launch {
    std::uint32_t index;
    std::uint32_t rows;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
