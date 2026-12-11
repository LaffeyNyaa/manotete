#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
inline constexpr int quant_dim = 256;
inline constexpr int channels = 1024;
inline constexpr int dac_entry = 1536;
inline constexpr int up_pw = 4096;
inline constexpr int dac_res_units = 3;
inline constexpr float convnext_eps = 1e-6F;
inline constexpr int gemm_block_floats = 16384;

inline constexpr int dac_dilations[dac_res_units] = {1, 3, 9};

/** Reserves a decoder state slot, replacing any buffer it already owned. */
void state_alloc(std::unique_ptr<float[]> &slot, std::size_t count);

float *alloc(ops::arena &memory, std::size_t count);

/**
 * Causal one dimensional convolution over an input prefixed by the persistent
 * state window; out holds frames * out_channels floats.
 */
int conv_causal(ops::arena &memory, const ops::packed_weight &w,
                const ops::packed_weight &b, float *state,
                std::size_t state_frames, const float *x, int frames,
                int in_channels, int out_channels, int kernel, int dilation,
                int groups, float *out);

/** The weight and bias of one convolution, bundled so a swapped call cannot
    compile. */
struct conv_affine {
    const ops::packed_weight &w;
    const ops::packed_weight &b;
};

/** The channel and kernel extents a conv_transpose maps through. */
struct conv_transpose_shape {
    int in_channels;
    int out_channels;
    int kernel;
    int stride;
};

/** Transposed convolution that carries a persistent tail across chunks. */
int conv_transpose(ops::arena &memory, const conv_affine &affine, float *state,
                   int trim, const float *x, int frames,
                   const conv_transpose_shape &shape, float *out);

/** The two per-channel gain tables of one snake activation. */
struct snake_gains {
    const float *alpha;
    const float *beta;
};

/** The time and channel extents one activation covers. */
struct snake_shape {
    int frames;
    int channel_count;
};

/** Snake activation over a frame major buffer. */
void snake(const float *x, const snake_gains &gains, const snake_shape &shape,
           float *out);

/** One convnext upsample block with persistent depthwise state. */
int convnext(decoder &weights, persistence &state, ops::arena &memory,
             int block, float *x, int frames, int channel_count);

/** The window extent and its first rope position; int and float convert into
    each other, so a swapped call must be caught at the signature. */
struct transformer_window {
    int frames;
    float base;
};

/** One sliding window transformer layer with persistent key/value state. */
int transformer_layer_forward(decoder &weights, persistence &state,
                              ops::arena &memory, int layer, float *cur,
                              transformer_window window);
} // namespace manotete::inference::tts
