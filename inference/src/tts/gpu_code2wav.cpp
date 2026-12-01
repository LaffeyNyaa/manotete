#include "mano/inference/tts/gpu_pipeline.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "mano/inference/log.h"
#include "mano/inference/tts/gpu_code2wav.h"
#include "mano/inference/tts/state.h"
#include "mano/inference/tts/weights.h"

namespace mano::inference::tts {
namespace {

void zero(gpu::device &device, gpu::buffer_id id, const float *zeros,
          std::size_t elements) {
    device.buffer_upload(id, zeros, elements * sizeof(float), 0);
}

} // namespace

pipeline::pipeline() = default;

pipeline::~pipeline() = default;

std::size_t gpu_code2wav_required_bytes(const decoder &cw) {
    if (cw.transformer_n_layer <= 0 || cw.transformer_n_embd <= 0 ||
        cw.up_n_block <= 0 || cw.dac_n_block <= 0) {
        return 0;
    }

    try {
        code2wav_decoder probe;
        std::size_t total = 0;
        collect(cw, nullptr, probe, &total);
        return total + code2wav_arena_bytes(cw);
    } catch (...) {
        return 0;
    }
}

void gpu_code2wav_reset(const decoder &cw, pipeline &tg) {
    if (tg.waveform == nullptr || tg.device == nullptr) {
        return;
    }

    try {
        code2wav_decoder &dev = *tg.waveform;
        gpu::device &device = *tg.device;

        const std::size_t n_embd =
            static_cast<std::size_t>(cw.transformer_n_embd);

        const std::size_t kv_ch =
            static_cast<std::size_t>(cw.transformer_n_head_kv) *
            static_cast<std::size_t>(cw.transformer_head_dim);

        const std::size_t prefix =
            static_cast<std::size_t>(cw.transformer_swa) - 1u;

        const std::size_t ch = channels;
        device.arena_reset(gpu::buffer_owner::Speech);
        dev.transformer_pos = 0.0f;
        std::size_t state_max = prefix * kv_ch;

        if (6u * ch > state_max) {
            state_max = 6u * ch;
        }

        for (int i = 0; i < cw.dac_n_block; ++i) {
            const std::size_t oc =
                static_cast<std::size_t>(cw.dac_out_channels[i]);

            for (int r = 0; r < cw.dac_n_res; ++r) {
                const std::size_t dilation =
                    static_cast<std::size_t>(dilations[r]);

                const std::size_t state = 6u * dilation * oc;

                if (state > state_max) {
                    state_max = state;
                }
            }
        }

        if (state_max == 0) {
            return;
        }

        const std::vector<float> zeros(state_max, 0.0f);
        bool ok = true;
        zero(device, dev.pre_conv_state, zeros.data(), 2u * n_embd);
        zero(device, dev.dac_entry_state, zeros.data(), 6u * ch);

        zero(device, dev.post_state, zeros.data(),
             6u * static_cast<std::size_t>(
                      cw.dac_out_channels[cw.dac_n_block - 1]));

        for (int l = 0; l < cw.transformer_n_layer && ok; ++l) {
            zero(device, dev.transformer[l].state, zeros.data(),
                 prefix * kv_ch);

            zero(device, dev.transformer[l].v_state, zeros.data(),
                 prefix * kv_ch);
        }

        for (int i = 0; i < cw.up_n_block && ok; ++i) {
            zero(device, dev.up[i].dw_state, zeros.data(), 6u * ch);
        }

        for (int i = 0; i < cw.dac_n_block && ok; ++i) {
            const std::size_t oc =
                static_cast<std::size_t>(cw.dac_out_channels[i]);

            const std::size_t stride =
                static_cast<std::size_t>(cw.dac_strides[i]);

            zero(device, dev.dac[i].tail, zeros.data(), stride * oc);

            for (int r = 0; r < cw.dac_n_res && ok; ++r) {
                const std::size_t dilation =
                    static_cast<std::size_t>(dilations[r]);

                zero(device, dev.dac[i].res[r].state, zeros.data(),
                     6u * dilation * oc);
            }
        }
    } catch (...) {
        // Reset failures are non fatal; the next decode uploads fresh state.
    }
}

void gpu_code2wav_release(pipeline &tg) { tg.waveform.reset(); }

bool gpu_code2wav_attach(const decoder &cw, pipeline &tg) {
    if (tg.device == nullptr) {
        return false;
    }

    try {
        auto dev = std::make_unique<code2wav_decoder>();
        std::size_t total = 0;
        collect(cw, tg.device, *dev, &total);

        dev->rope_scale =
            std::pow(cw.transformer_rope_base,
                     -2.0f / static_cast<float>(cw.transformer_head_dim));

        tg.waveform = std::move(dev);
        gpu_code2wav_reset(cw, tg);
        return true;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::Code2WavAttachError,
                                    error.what());

        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::Code2WavAttachError,
                                    "unknown error");

        return false;
    }
}

int gpu_code2wav_decode(const decoder &cw, pipeline &tg,
                        const std::int32_t *codes_group_major, int frame_count,
                        float *out_pcm) {
    if (tg.waveform == nullptr || codes_group_major == nullptr ||
        frame_count <= 0 || out_pcm == nullptr) {
        return -1;
    }

    try {
        std::int32_t padded[codebooks * window_frames];

        std::vector<float> batch_pcm(static_cast<std::size_t>(window_frames) *
                                     samples_per_frame);

        std::size_t written = 0;

        for (int start = 0; start < frame_count; start += window_frames) {
            int frames = frame_count - start;

            if (frames > window_frames) {
                frames = window_frames;
            }

            std::memset(padded, 0, sizeof(padded));

            for (int g = 0; g < codebooks; ++g) {
                std::memcpy(
                    padded + static_cast<std::size_t>(g) * window_frames,
                    codes_group_major +
                        static_cast<std::size_t>(g) * frame_count + start,
                    static_cast<std::size_t>(frames) * sizeof(std::int32_t));
            }

            batch(cw, tg, padded, static_cast<std::uint32_t>(frames),
                  batch_pcm.data());

            std::memcpy(out_pcm + written, batch_pcm.data(),
                        static_cast<std::size_t>(frames) * samples_per_frame *
                            sizeof(float));

            written += static_cast<std::size_t>(frames) * samples_per_frame;
        }

        return 0;
    } catch (...) {
        return -1;
    }
}

} // namespace mano::inference::tts
