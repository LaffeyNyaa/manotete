#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/log.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/synthesizer_state.h"

namespace manotete::inference::tts {
synthesis decode_utterance(synthesizer_state &state, runtime &run,
                           const generated_frames &generated) {
    const int frame_count = generated.frame_count;

    fit(state.host.group, static_cast<std::size_t>(frame_count) * codebooks);
    std::int32_t *group = state.host.group.data();

    synthesis out;
    out.completed = generated.completed;

    out.samples.resize(static_cast<std::size_t>(frame_count) *
                       samples_per_frame);

    for (int g = 0; g < codebooks; ++g) {
        for (int t = 0; t < frame_count; ++t) {
            group[static_cast<std::size_t>(g) * frame_count + t] =
                generated.codes[static_cast<std::size_t>(t) * codebooks + g];
        }
    }

    const std::uint64_t wave_started = now_ms();

    if (code2wav_decode(state.waveform, state.waveform_state, run, group,
                        frame_count, out.samples.data()) != 0) {
        throw std::runtime_error("waveform decoding failed");
    }

    log_record(manotete_log_level::Info, manotete_log_stage::WaveformDecoded,
               static_cast<std::int64_t>(now_ms() - wave_started));

    return out;
}

bool decode_utterance_stream(
    synthesizer_state &state, runtime &run, std::string_view text,
    std::string_view language, std::span<const float> speaker,
    std::uint32_t seed, std::uint32_t frame_limit,
    const std::function<bool()> &cancelled,
    const std::function<void(const float *, std::size_t, std::int32_t)>
        &on_chunk) {
    const bool keep_waveform = std::getenv("MANOTETE_WAVE_PARITY") != nullptr &&
                               state.gpu != nullptr &&
                               state.gpu->waveform != nullptr;

    std::vector<std::int32_t> pending(
        static_cast<std::size_t>(stream_chunk_frames) * codebooks);

    std::vector<std::int32_t> group(
        static_cast<std::size_t>(stream_chunk_frames) * codebooks);

    std::vector<float> chunk_pcm(static_cast<std::size_t>(stream_chunk_frames) *
                                 samples_per_frame);

    std::vector<float> digest_pcm;

    int pending_count = 0;
    std::int64_t decode_ms = 0;

    const auto decode_chunk = [&](int frames) {
        for (int g = 0; g < codebooks; ++g) {
            for (int t = 0; t < frames; ++t) {
                group[static_cast<std::size_t>(g) * frames + t] =
                    pending[static_cast<std::size_t>(t) * codebooks + g];
            }
        }

        const std::uint64_t started = now_ms();

        if (code2wav_decode(state.waveform, state.waveform_state, run,
                            group.data(), frames, chunk_pcm.data(),
                            false) != 0) {
            throw std::runtime_error("waveform decoding failed");
        }

        decode_ms += static_cast<std::int64_t>(now_ms() - started);

        const std::size_t count =
            static_cast<std::size_t>(frames) * samples_per_frame;

        if (keep_waveform) {
            digest_pcm.insert(digest_pcm.end(), chunk_pcm.data(),
                              chunk_pcm.data() + count);
        }

        if (on_chunk) {
            on_chunk(chunk_pcm.data(), count, pcm_sample_rate);
        }
    };

    const generated_frames generated = generate_frames(
        state, run, text, language, speaker,
        {.seed = seed, .frame_limit = frame_limit}, cancelled,

        [&](const std::int32_t *frame_codes) {
            std::memcpy(pending.data() +
                            static_cast<std::size_t>(pending_count) * codebooks,
                        frame_codes, codebooks * sizeof(std::int32_t));

            pending_count += 1;

            if (pending_count == stream_chunk_frames) {
                decode_chunk(pending_count);
                pending_count = 0;
            }
        });

    if (pending_count > 0) {
        decode_chunk(pending_count);
    }

    log_record(manotete_log_level::Info, manotete_log_stage::WaveformDecoded,
               decode_ms);

    if (keep_waveform) {
        std::vector<std::int32_t> full(
            static_cast<std::size_t>(generated.frame_count) * codebooks);

        for (int g = 0; g < codebooks; ++g) {
            for (int t = 0; t < generated.frame_count; ++t) {
                full[static_cast<std::size_t>(g) * generated.frame_count + t] =
                    generated
                        .codes[static_cast<std::size_t>(t) * codebooks + g];
            }
        }

        code2wav_report_digest(full.data(), generated.frame_count,
                               digest_pcm.data());
    }

    return generated.completed;
}

std::vector<float> prompt_forward_logits(synthesizer_state &state, runtime &run,
                                         std::string_view text,
                                         std::string_view language,
                                         std::span<const float> speaker) {
    if (!speaker.empty() && speaker.size() != spk_dim) {
        throw std::invalid_argument("speaker embedding size mismatch");
    }

    predictor_reset(state.predictor, run);
    std::vector<float> logits(static_cast<std::size_t>(state.backbone.vocab));

    if (backbone_prompt_logits(
            state.backbone, run, state.tokens, std::string(text).c_str(),
            std::string(language).c_str(),
            speaker.empty() ? nullptr : speaker.data(), logits.data()) != 0) {
        throw std::runtime_error("prompt logits failed");
    }

    return logits;
}

std::vector<float>
forced_waveform(synthesizer_state &state, runtime &run, std::string_view text,
                std::string_view language, std::span<const float> speaker,
                const std::int32_t *codes, std::size_t frame_count) {
    if (codes == nullptr || frame_count == 0 ||
        frame_count > static_cast<std::size_t>(max_frames)) {
        throw std::invalid_argument("invalid forced audio codes");
    }

    if (!speaker.empty() && speaker.size() != spk_dim) {
        throw std::invalid_argument("speaker embedding size mismatch");
    }

    reset_generation(state, run);
    float *raw_rows = nullptr;

    const float *speaker_row = speaker.empty() ? nullptr : speaker.data();

    const int row_count = backbone_build_prompt(
        state.backbone, state.tokens,

        prompt_text{.text = std::string(text).c_str(),
                    .language = std::string(language).c_str()},

        speaker_row, &raw_rows);

    if (row_count < 0) {
        throw std::runtime_error("failed to build the synthesis prompt");
    }

    std::unique_ptr<float[]> rows(raw_rows);

    std::vector<float> out;

    try {
        std::vector<float> h_state(
            static_cast<std::size_t>(state.backbone.n_embd));

        if (backbone_prefill(state.backbone, run, rows.get(), row_count,
                             prompt_prefix_rows(speaker_row), h_state.data(),
                             nullptr) != 0) {
            throw std::runtime_error("backbone prefill failed");
        }

        std::vector<std::int32_t> group(frame_count * codebooks);
        out.resize(frame_count * samples_per_frame);

        for (std::size_t g = 0; g < codebooks; ++g) {
            for (std::size_t t = 0; t < frame_count; ++t) {
                group[g * frame_count + t] = codes[t * codebooks + g];
            }
        }

        if (code2wav_decode(state.waveform, state.waveform_state, run,
                            group.data(), static_cast<int>(frame_count),
                            out.data()) != 0) {
            throw std::runtime_error("waveform decoding failed");
        }
    } catch (...) {
        rows.reset();
        state.arena.reset();
        throw;
    }

    rows.reset();
    state.arena.reset();
    return out;
}
} // namespace manotete::inference::tts
