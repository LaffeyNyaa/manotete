/* Code to waveform decoder: batch orchestration and public entries. */

#include "mano/inference/tts/state.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "mano/inference/log.h"

#include "mano/inference/tts/code2wav_net.h"
#include "mano/inference/tts/gpu_pipeline.h"

namespace mano::inference::tts {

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

/** Reports a digest of the decoded waveform, so two builds given the same
    codes can be compared for bit equality. Set MANO_WAVE_PARITY to enable. */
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

    log_record(mano_log_level::Info, mano_log_stage::WaveDigest,
               std::format("codes {:x} pcm {:x} peak {:g} rms {:g}",
                           digest_hash(codes, code_bytes),
                           digest_hash(device_pcm, count * sizeof(float)), peak,
                           std::sqrt(energy / static_cast<double>(count))));
}

} // namespace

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

    ops::add(hidden, ac,
             static_cast<std::size_t>(frames) *
                 static_cast<std::size_t>(weights.transformer_n_embd),
             hidden);

    if (conv_causal(memory, weights.pre_conv_w, weights.pre_conv_b,
                    state.pre_conv, 2, hidden, frames,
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
        if (transformer_layer_forward(weights, state, memory, l, cur, frames,
                                      base) != 0) {
            return -1;
        }
    }

    state.transformer_pos = base + static_cast<float>(frames);

    ops::rms_norm(
        cur, static_cast<const float *>(weights.transformer_output_norm_w.data),
        frames, weights.transformer_n_embd, weights.transformer_eps, cur);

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

            if (conv_transpose(memory, weights.up[i].conv_w,
                               weights.up[i].conv_b, nullptr, 0, src,
                               cur_frames, channels, channels, 2, 2, up) != 0) {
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
                        state.dac_entry, 6, src, cur_frames, channels,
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

            snake(src, static_cast<const float *>(blk.act_alpha.data),
                  static_cast<const float *>(blk.act_beta.data), cur_frames,
                  block_channels, act);

            const int out_frames = cur_frames * stride;

            float *tr =
                alloc(memory, static_cast<std::size_t>(out_frames) *
                                  static_cast<std::size_t>(out_channels));

            if (conv_transpose(memory, blk.conv_w, blk.conv_b,
                               state.dac_tail[i], stride, act, cur_frames,
                               block_channels, out_channels, kernel, stride,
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

                snake(src, static_cast<const float *>(res.act1_alpha.data),
                      static_cast<const float *>(res.act1_beta.data),
                      cur_frames, block_channels, act1);

                if (conv_causal(memory, res.conv1_w, res.conv1_b,
                                state.dac_res[i][r],
                                6U * static_cast<std::size_t>(dilation), act1,
                                cur_frames, block_channels, block_channels, 7,
                                dilation, 1, conv1) != 0) {
                    return -1;
                }

                snake(conv1, static_cast<const float *>(res.act2_alpha.data),
                      static_cast<const float *>(res.act2_beta.data),
                      cur_frames, block_channels, act2);

                if (conv_causal(memory, res.conv2_w, res.conv2_b, nullptr, 0,
                                act2, cur_frames, block_channels,
                                block_channels, 1, 1, 1, conv2) != 0) {
                    return -1;
                }

                ops::add(src, conv2,
                         static_cast<std::size_t>(cur_frames) *
                             static_cast<std::size_t>(block_channels),
                         src);

                memory.rewind(rmark);
            }
        }

        float *post =
            alloc(memory, static_cast<std::size_t>(cur_frames) *
                              static_cast<std::size_t>(block_channels));

        float *out = alloc(memory, static_cast<std::size_t>(cur_frames));

        snake(src, static_cast<const float *>(weights.post_snake_alpha.data),
              static_cast<const float *>(weights.post_snake_beta.data),
              cur_frames, block_channels, post);

        if (conv_causal(memory, weights.post_conv_w, weights.post_conv_b,
                        state.post_conv, 6, post, cur_frames, block_channels, 1,
                        7, 1, 1, out) != 0) {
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
        state_alloc(&state.transformer_k[l], kv_frames * kv_ch);
        state_alloc(&state.transformer_v[l], kv_frames * kv_ch);
    }

    state_alloc(&state.pre_conv,
                2U * static_cast<std::size_t>(weights.transformer_n_embd));

    for (int i = 0; i < weights.up_n_block; ++i) {
        state_alloc(&state.up_dwconv[i], 6U * channels);
    }

    state_alloc(&state.dac_entry, 6U * channels);

    for (int i = 0; i < weights.dac_n_block; ++i) {
        state_alloc(&state.dac_tail[i],
                    static_cast<std::size_t>(weights.dac_strides[i]) *
                        static_cast<std::size_t>(weights.dac_out_channels[i]));

        for (int r = 0; r < weights.dac_n_res; ++r) {
            state_alloc(
                &state.dac_res[i][r],
                6U * static_cast<std::size_t>(dac_dilations[r]) *
                    static_cast<std::size_t>(weights.dac_out_channels[i]));
        }
    }

    state_alloc(&state.post_conv,
                6U * static_cast<std::size_t>(weights.dac_out_channels[3]));
}

void code2wav_report_digest(const std::int32_t *codes_group_major,
                            int frame_count, const float *pcm) {
    if (std::getenv("MANO_WAVE_PARITY") != nullptr) {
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

    std::array<std::int32_t, codebooks * window_frames> padded{};

    ops::arena &memory = *execution.scratch;

    std::vector<float> batch_pcm(static_cast<std::size_t>(window_frames) *
                                 samples_per_frame);

    std::size_t written = 0;

    for (int start = 0; start < frame_count; start += window_frames) {
        int frames = frame_count - start;

        if (frames > window_frames) {
            frames = window_frames;
        }

        std::memset(padded.data(), 0, padded.size() * sizeof(std::int32_t));

        for (int g = 0; g < codebooks; ++g) {
            std::memcpy(
                padded.data() + static_cast<std::size_t>(g) * window_frames,
                codes_group_major + static_cast<std::size_t>(g) * frame_count +
                    start,
                static_cast<std::size_t>(frames) * sizeof(std::int32_t));
        }

        if (batch(weights, state, memory, padded.data(), frames,
                  batch_pcm.data()) != 0) {
            return -1;
        }

        std::memcpy(out_pcm + written, batch_pcm.data(),
                    static_cast<std::size_t>(frames) * samples_per_frame *
                        sizeof(float));

        written += static_cast<std::size_t>(frames) * samples_per_frame;
    }

    return 0;
}

} // namespace mano::inference::tts
