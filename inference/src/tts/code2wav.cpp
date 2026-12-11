#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "manotete/inference/log.h"
#include "manotete/inference/tts/code2wav_net.h"
#include "manotete/inference/tts/code2wav_window.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
namespace {
std::uint64_t digest_hash(const void *data, std::size_t bytes) {
    const unsigned char *bytes_in = static_cast<const unsigned char *>(data);

    std::uint64_t hash = 1469598103934665603ULL;

    for (std::size_t i = 0; i < bytes; ++i) {
        hash ^= bytes_in[i];
        hash *= 1099511628211ULL;
    }

    return hash;
}

std::int64_t pack_levels(float peak, float rms) {
    const std::uint64_t peak_bits =
        static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(peak));

    const std::uint64_t rms_bits =
        static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(rms));

    return static_cast<std::int64_t>((peak_bits << 32u) | rms_bits);
}

/** Logs the code and PCM digests that pin waveform parity; gated by
    MANOTETE_WAVE_PARITY. */
void report_wave_digest(const std::int32_t *codes, int frame_count,
                        const float *device_pcm) {
    const std::size_t count = static_cast<std::size_t>(frame_count) *
                              static_cast<std::size_t>(samples_per_frame);

    double energy = 0.0;
    float peak = 0.0F;

    for (std::size_t i = 0; i < count; ++i) {
        const float magnitude = std::fabs(device_pcm[i]);

        if (magnitude > peak) {
            peak = magnitude;
        }

        energy += static_cast<double>(device_pcm[i]) *
                  static_cast<double>(device_pcm[i]);
    }

    const std::size_t code_bytes = static_cast<std::size_t>(frame_count) *
                                   static_cast<std::size_t>(codebooks) *
                                   sizeof(std::int32_t);

    const double rms = std::sqrt(energy / static_cast<double>(count));

    log_record(manotete_log_level::Info, manotete_log_stage::WaveDigest,
               static_cast<std::int64_t>(digest_hash(codes, code_bytes)),
               static_cast<std::int64_t>(
                   digest_hash(device_pcm, count * sizeof(float))),
               pack_levels(peak, static_cast<float>(rms)));
}

/** Decodes one emitted window into PCM; persistence carries the convolution
    tails into the next window. */
int batch(decoder &weights, persistence &state, ops::arena &memory,
          const std::int32_t *codes, int emit_frames, float *pcm) {
    if (emit_frames <= 0 || emit_frames > window_frames) {
        return -1;
    }

    const int frames = emit_frames;

    if (state.pre_conv == nullptr || state.transformer_k[0] == nullptr ||
        state.transformer_v[0] == nullptr || state.up_dwconv[0] == nullptr ||
        state.dac_entry == nullptr || state.dac_tail[0] == nullptr ||
        state.dac_res[0][0] == nullptr || state.post_conv == nullptr) {
        return -1;
    }

    memory.reset();
    float *sem = alloc(memory, static_cast<std::size_t>(frames) * quant_dim);
    float *acc = alloc(memory, static_cast<std::size_t>(frames) * quant_dim);
    float *row = alloc(memory, quant_dim);

    float *hidden =
        alloc(memory, static_cast<std::size_t>(frames) *
                          static_cast<std::size_t>(weights.transformer_n_embd));

    float *ac =
        alloc(memory, static_cast<std::size_t>(frames) *
                          static_cast<std::size_t>(weights.transformer_n_embd));

    float *x = alloc(memory, static_cast<std::size_t>(frames) * channels);

    float *cur =
        alloc(memory, static_cast<std::size_t>(frames) *
                          static_cast<std::size_t>(weights.transformer_n_embd));

    float *dec = alloc(memory, static_cast<std::size_t>(frames) * channels);

    for (int i = 0; i < frames; ++i) {
        weight_row(weights.quant_first_codebook, quant_dim,
                   static_cast<std::uint64_t>(codes[i]),
                   sem + static_cast<std::size_t>(i) * quant_dim);

        std::memset(acc + static_cast<std::size_t>(i) * quant_dim, 0,
                    quant_dim * sizeof(float));

        for (int g = 1; g < codebooks; ++g) {
            const std::int32_t code =
                codes[static_cast<std::size_t>(g) * window_frames + i];

            weight_row(weights.quant_rest_codebook, quant_dim,
                       static_cast<std::uint64_t>(g - 1) * 2048U +
                           static_cast<std::uint64_t>(code),
                       row);

            ops::add(acc + static_cast<std::size_t>(i) * quant_dim, row,
                     quant_dim, acc + static_cast<std::size_t>(i) * quant_dim);
        }
    }

    if (ops::linear(sem, weights.quant_first_out_proj.data,
                    weights.quant_first_out_proj.type, frames, quant_dim,
                    weights.transformer_n_embd, hidden, memory) != 0 ||
        ops::linear(acc, weights.quant_rest_out_proj.data,
                    weights.quant_rest_out_proj.type, frames, quant_dim,
                    weights.transformer_n_embd, ac, memory) != 0) {
        return -1;
    }

    ops::add(
        hidden, ac,
        static_cast<int>(static_cast<std::size_t>(frames) *
                         static_cast<std::size_t>(weights.transformer_n_embd)),
        hidden);

    if (conv_causal(memory, weights.pre_conv_w, weights.pre_conv_b,
                    state.pre_conv.get(), 2, hidden, frames,
                    weights.transformer_n_embd, channels, 3, 1, 1, x) != 0) {
        return -1;
    }

    if (ops::linear(x, weights.transformer_in_proj_w.data,
                    weights.transformer_in_proj_w.type, frames, channels,
                    weights.transformer_n_embd, cur, memory) != 0) {
        return -1;
    }

    for (int i = 0; i < frames; ++i) {
        ops::add(cur + static_cast<std::size_t>(i) *
                           static_cast<std::size_t>(weights.transformer_n_embd),
                 static_cast<const float *>(weights.transformer_in_proj_b.data),
                 weights.transformer_n_embd,
                 cur +
                     static_cast<std::size_t>(i) *
                         static_cast<std::size_t>(weights.transformer_n_embd));
    }

    const float base = state.transformer_pos;

    for (int l = 0; l < weights.transformer_n_layer; ++l) {
        if (transformer_layer_forward(weights, state, memory, l, cur,
                                      {.frames = frames, .base = base}) != 0) {
            return -1;
        }
    }

    state.transformer_pos = base + static_cast<float>(frames);

    ops::rms_norm(

        ops::rms_norm_inputs{.x = cur,
                             .weight = static_cast<const float *>(
                                 weights.transformer_output_norm_w.data)},

        ops::norm_shape{.rows = frames,
                        .dim = weights.transformer_n_embd,
                        .eps = weights.transformer_eps},

        cur);

    if (ops::linear(cur, weights.transformer_out_proj_w.data,
                    weights.transformer_out_proj_w.type, frames,
                    weights.transformer_n_embd, channels, dec, memory) != 0) {
        return -1;
    }

    for (int i = 0; i < frames; ++i) {
        ops::add(
            dec + static_cast<std::size_t>(i) * channels,
            static_cast<const float *>(weights.transformer_out_proj_b.data),
            channels, dec + static_cast<std::size_t>(i) * channels);
    }

    const int chunk = 8;

    for (int off = 0; off < emit_frames; off += chunk) {
        const std::size_t mark = memory.used();
        int cur_frames = std::min(chunk, emit_frames - off);
        float *src = dec + static_cast<std::size_t>(off) * channels;

        for (int i = 0; i < weights.up_n_block; ++i) {
            const int out_frames = cur_frames * 2;

            float *up =
                alloc(memory, static_cast<std::size_t>(out_frames) * channels);

            if (conv_transpose(
                    memory,
                    {.w = weights.up[i].conv_w, .b = weights.up[i].conv_b},

                    nullptr, 0, src, cur_frames,

                    {.in_channels = channels,
                     .out_channels = channels,
                     .kernel = 2,
                     .stride = 2},

                    up) != 0) {
                return -1;
            }

            if (convnext(weights, state, memory, i, up, out_frames, channels) !=
                0) {
                return -1;
            }

            src = up;
            cur_frames = out_frames;
        }

        float *entry =
            alloc(memory, static_cast<std::size_t>(cur_frames) * dac_entry);

        if (conv_causal(memory, weights.dac_entry_w, weights.dac_entry_b,
                        state.dac_entry.get(), 6, src, cur_frames, channels,
                        dac_entry, 7, 1, 1, entry) != 0) {
            return -1;
        }

        src = entry;
        int block_channels = dac_entry;

        for (int i = 0; i < weights.dac_n_block; ++i) {
            const dac_block &blk = weights.dac[i];
            const int out_channels = weights.dac_out_channels[i];
            const int stride = weights.dac_strides[i];
            const int kernel = weights.dac_kernels[i];

            float *act =
                alloc(memory, static_cast<std::size_t>(cur_frames) *
                                  static_cast<std::size_t>(block_channels));

            snake(src,

                  {.alpha = static_cast<const float *>(blk.act_alpha.data),
                   .beta = static_cast<const float *>(blk.act_beta.data)},

                  {.frames = cur_frames, .channel_count = block_channels}, act);

            const int out_frames = cur_frames * stride;

            float *tr =
                alloc(memory, static_cast<std::size_t>(out_frames) *
                                  static_cast<std::size_t>(out_channels));

            if (conv_transpose(memory, {.w = blk.conv_w, .b = blk.conv_b},

                               state.dac_tail[i].get(), stride, act, cur_frames,

                               {.in_channels = block_channels,
                                .out_channels = out_channels,
                                .kernel = kernel,
                                .stride = stride},

                               tr) != 0) {
                return -1;
            }

            src = tr;
            cur_frames = out_frames;
            block_channels = out_channels;

            for (int r = 0; r < weights.dac_n_res; ++r) {
                const residual_unit &res = blk.res[r];
                const int dilation = dac_dilations[r];
                const std::size_t rmark = memory.used();

                float *act1 =
                    alloc(memory, static_cast<std::size_t>(cur_frames) *
                                      static_cast<std::size_t>(block_channels));

                float *conv1 =
                    alloc(memory, static_cast<std::size_t>(cur_frames) *
                                      static_cast<std::size_t>(block_channels));

                float *act2 =
                    alloc(memory, static_cast<std::size_t>(cur_frames) *
                                      static_cast<std::size_t>(block_channels));

                float *conv2 =
                    alloc(memory, static_cast<std::size_t>(cur_frames) *
                                      static_cast<std::size_t>(block_channels));

                snake(src,

                      {.alpha = static_cast<const float *>(res.act1_alpha.data),
                       .beta = static_cast<const float *>(res.act1_beta.data)},

                      {.frames = cur_frames, .channel_count = block_channels},
                      act1);

                if (conv_causal(memory, res.conv1_w, res.conv1_b,
                                state.dac_res[i][r].get(),
                                6U * static_cast<std::size_t>(dilation), act1,
                                cur_frames, block_channels, block_channels, 7,
                                dilation, 1, conv1) != 0) {
                    return -1;
                }

                snake(conv1,

                      {.alpha = static_cast<const float *>(res.act2_alpha.data),
                       .beta = static_cast<const float *>(res.act2_beta.data)},

                      {.frames = cur_frames, .channel_count = block_channels},
                      act2);

                if (conv_causal(memory, res.conv2_w, res.conv2_b, nullptr, 0,
                                act2, cur_frames, block_channels,
                                block_channels, 1, 1, 1, conv2) != 0) {
                    return -1;
                }

                ops::add(
                    src, conv2,
                    static_cast<int>(static_cast<std::size_t>(cur_frames) *
                                     static_cast<std::size_t>(block_channels)),
                    src);

                memory.rewind(rmark);
            }
        }

        float *post =
            alloc(memory, static_cast<std::size_t>(cur_frames) *
                              static_cast<std::size_t>(block_channels));

        float *out = alloc(memory, static_cast<std::size_t>(cur_frames));

        snake(
            src,

            {.alpha = static_cast<const float *>(weights.post_snake_alpha.data),
             .beta = static_cast<const float *>(weights.post_snake_beta.data)},

            {.frames = cur_frames, .channel_count = block_channels}, post);

        if (conv_causal(memory, weights.post_conv_w, weights.post_conv_b,
                        state.post_conv.get(), 6, post, cur_frames,
                        block_channels, 1, 7, 1, 1, out) != 0) {
            return -1;
        }

        for (int i = 0; i < cur_frames; ++i) {
            float sample = out[i];

            if (sample > 1.0F) {
                sample = 1.0F;
            } else if (sample < -1.0F) {
                sample = -1.0F;
            }

            pcm[static_cast<std::size_t>(off) * samples_per_frame +
                static_cast<std::size_t>(i)] = sample;
        }

        memory.rewind(mark);
    }

    memory.reset();
    return 0;
}
} // namespace

void code2wav_reset(decoder &weights, persistence &state, runtime &execution) {
    if (execution.gpu != nullptr && execution.gpu->waveform != nullptr) {
        gpu_code2wav_reset(weights, *execution.gpu);
        return;
    }

    const std::size_t kv_frames =
        static_cast<std::size_t>(weights.transformer_swa) - 1U;

    const std::size_t kv_ch =
        static_cast<std::size_t>(weights.transformer_n_head_kv) *
        static_cast<std::size_t>(weights.transformer_head_dim);

    state.transformer_pos = 0.0F;

    for (int l = 0; l < weights.transformer_n_layer; ++l) {
        state_alloc(state.transformer_k[l], kv_frames * kv_ch);
        state_alloc(state.transformer_v[l], kv_frames * kv_ch);
    }

    state_alloc(state.pre_conv,
                2U * static_cast<std::size_t>(weights.transformer_n_embd));

    for (int i = 0; i < weights.up_n_block; ++i) {
        state_alloc(state.up_dwconv[i],
                    6U * static_cast<std::size_t>(channels));
    }

    state_alloc(state.dac_entry, 6U * static_cast<std::size_t>(channels));

    for (int i = 0; i < weights.dac_n_block; ++i) {
        state_alloc(state.dac_tail[i],
                    static_cast<std::size_t>(weights.dac_strides[i]) *
                        static_cast<std::size_t>(weights.dac_out_channels[i]));

        for (int r = 0; r < weights.dac_n_res; ++r) {
            state_alloc(
                state.dac_res[i][r],
                6U * static_cast<std::size_t>(dac_dilations[r]) *
                    static_cast<std::size_t>(weights.dac_out_channels[i]));
        }
    }

    state_alloc(state.post_conv,
                6U * static_cast<std::size_t>(weights.dac_out_channels[3]));
}

void code2wav_report_digest(const std::int32_t *codes_group_major,
                            int frame_count, const float *pcm) {
    if (std::getenv("MANOTETE_WAVE_PARITY") != nullptr) {
        report_wave_digest(codes_group_major, frame_count, pcm);
    }
}

int code2wav_decode(decoder &weights, persistence &state, runtime &execution,
                    const std::int32_t *codes_group_major, int frame_count,
                    float *out_pcm, bool report_digest) {
    if (execution.gpu != nullptr && execution.gpu->waveform != nullptr) {
        const int result = gpu_code2wav_decode(
            weights, *execution.gpu, codes_group_major, frame_count, out_pcm);

        if (result == 0 && report_digest) {
            code2wav_report_digest(codes_group_major, frame_count, out_pcm);
        }

        return result;
    }

    ops::arena &memory = *execution.scratch;

    return decode_windows(
        codes_group_major, frame_count, out_pcm,
        [&](const std::int32_t *window_codes, int frames, float *window_pcm) {
            return batch(weights, state, memory, window_codes, frames,
                         window_pcm);
        });
}
} // namespace manotete::inference::tts
