#pragma once

#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {

inline constexpr std::uint32_t quant_dim = 256;
inline constexpr std::uint32_t channels = 1024;
inline constexpr std::uint32_t entry_channels = 1536;
inline constexpr std::uint32_t up_pw = 4096;
inline constexpr std::uint32_t chunk_count = 8;
inline constexpr float convnext_eps = 1e-6f;
inline constexpr std::uint32_t res_units = 3;

inline constexpr int dilations[res_units] = {1, 3, 9};

/** One affine weight pair resident on the device. */
struct affine {
    ops::weight_type type = ops::weight_type::F32;
    gpu::buffer_id weight = 0;
    gpu::buffer_id bias = 0;
};

/** Device side transformer layer of the waveform decoder. */
struct code2wav_gpu_transformer_layer {
    gpu::buffer_id ln1 = 0;
    gpu::buffer_id ln2 = 0;
    gpu::buffer_id ls1 = 0;
    gpu::buffer_id ls2 = 0;
    affine q;
    affine k;
    affine v;
    affine o;
    affine gate;
    affine up;
    affine down;
    gpu::buffer_id state = 0;
    gpu::buffer_id v_state = 0;
};

/** Device side upsample block of the waveform decoder. */
struct code2wav_gpu_upsample {
    affine conv;
    affine dwconv;
    gpu::buffer_id norm_w = 0;
    gpu::buffer_id norm_b = 0;
    affine pw1;
    affine pw2;
    gpu::buffer_id gamma = 0;
    gpu::buffer_id dw_state = 0;
};

/** Device side residual unit of one DAC block. */
struct residual {
    affine conv1;
    gpu::buffer_id act1_alpha = 0;
    gpu::buffer_id act1_beta = 0;
    gpu::buffer_id act2_alpha = 0;
    gpu::buffer_id act2_beta = 0;
    affine conv2;
    gpu::buffer_id state = 0;
};

/** Device side transposed convolution block of the DAC decoder. */
struct dac {
    affine conv;
    gpu::buffer_id act_alpha = 0;
    gpu::buffer_id act_beta = 0;
    residual res[res_units];
    gpu::buffer_id tail = 0;
};

/** Device residency of the waveform decoder. */
struct code2wav_decoder {
    affine quant_first;
    affine quant_rest;
    affine pre_conv;
    affine transformer_in;
    affine transformer_out;
    code2wav_gpu_transformer_layer transformer[8];
    gpu::buffer_id output_norm = 0;
    code2wav_gpu_upsample up[2];
    affine dac_entry;
    dac dac[4];
    gpu::buffer_id post_alpha = 0;
    gpu::buffer_id post_beta = 0;
    affine post_conv;
    gpu::buffer_id pre_conv_state = 0;
    gpu::buffer_id dac_entry_state = 0;
    gpu::buffer_id post_state = 0;
    gpu::buffer_id x[2] = {0, 0};
    gpu::buffer_id dec = 0;
    gpu::buffer_id stage[2] = {0, 0};
    gpu::buffer_id pcm = 0;
    float transformer_pos = 0.0f;
    float rope_scale = 1.0f;
};

/** Decodes one window of codes into PCM with the device pipeline. */
void batch(const decoder &cw, pipeline &tg, const std::int32_t *codes,
           std::uint32_t sample_frames, float *out_pcm);

/**
 * Creates or sizes every waveform decoder resource; a null device only
 * accumulates the byte total.
 */
void collect(const decoder &cw, gpu::device *device, code2wav_decoder &dev,
             std::size_t *total);

/** Peak device arena bytes the waveform decoder needs mid window. */
std::size_t code2wav_arena_bytes(const decoder &cw);

} // namespace manotete::inference::tts
