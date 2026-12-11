#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "manotete/inference/log.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/synthesizer_state.h"

namespace manotete::inference::tts {
namespace {
std::uint32_t next_random(std::uint32_t &state) {
    std::uint32_t x = state;
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    state = x;
    return x;
}

float next_uniform(std::uint32_t &state) {
    return static_cast<float>(next_random(state) >> 8u) / 16777216.0F;
}

std::int32_t sample_token(host_pool &pool, const backbone &bb,
                          const sampling_config &sampling,
                          const std::int32_t *codes, int frame_count,
                          const float *logits, std::uint32_t &rng,
                          std::int32_t eos_token) {
    const int n_logits = bb.vocab - bb.logits_base;
    const float *source = logits + bb.logits_base;
    std::int32_t result = -1;
    int top_k = n_logits;

    fit(pool.work, static_cast<std::size_t>(n_logits));
    float *work = pool.work.data();

    std::memcpy(work, source,
                static_cast<std::size_t>(n_logits) * sizeof(float));

    fit(pool.scan, static_cast<std::size_t>(n_logits));
    float *scratch = pool.scan.data();

    if (sampling.penalty_repeat != 1.0F && frame_count > 0) {
        int start = frame_count - penalty_window;

        if (start < 0) {
            start = 0;
        }

        for (int frame = start; frame < frame_count; ++frame) {
            const std::int32_t id =
                bb.logits_base + codes[static_cast<std::size_t>(frame) *
                                       static_cast<std::size_t>(codebooks)];

            if (id >= bb.logits_base && id < bb.vocab) {
                const int local = id - bb.logits_base;

                work[local] = work[local] <= 0.0F
                                  ? work[local] * sampling.penalty_repeat
                                  : work[local] / sampling.penalty_repeat;
            }
        }
    }

    if (sampling.temperature > 0.0F && sampling.temperature != 1.0F) {
        for (int i = 0; i < n_logits; ++i) {
            work[i] /= sampling.temperature;
        }
    }

    top_k = n_logits;

    if (sampling.top_k > 0 && sampling.top_k < n_logits) {
        top_k = sampling.top_k;
    }

    fit(pool.candidates, static_cast<std::size_t>(top_k));
    std::int32_t *candidates = pool.candidates.data();

    std::memcpy(scratch, work,
                static_cast<std::size_t>(n_logits) * sizeof(float));

    for (int c = 0; c < top_k; ++c) {
        int best = 0;

        for (int i = 1; i < n_logits; ++i) {
            if (scratch[i] > scratch[best]) {
                best = i;
            }
        }

        candidates[c] = best;
        scratch[best] = -INFINITY;
    }

    for (int i = 1; i < top_k; ++i) {
        const std::int32_t id = candidates[i];
        const float value = work[id];
        int j = i - 1;

        while (j >= 0 && work[candidates[j]] < value) {
            candidates[j + 1] = candidates[j];
            --j;
        }

        candidates[j + 1] = id;
    }

    if (bb.logits_base + candidates[0] == eos_token) {
        return eos_token;
    }

    {
        fit(pool.probs, static_cast<std::size_t>(top_k));
        float *probs = pool.probs.data();
        const float max_logit = work[candidates[0]];
        float sum = 0.0F;

        for (int i = 0; i < top_k; ++i) {
            probs[i] = std::exp(work[candidates[i]] - max_logit);
            sum += probs[i];
        }

        int keep = top_k;

        if (sampling.top_p < 1.0F) {
            float cdf = 0.0F;

            for (int i = 0; i < top_k; ++i) {
                cdf += probs[i] / sum;

                if (cdf >= sampling.top_p) {
                    keep = i + 1;
                    break;
                }
            }
        }

        float kept = 0.0F;

        for (int i = 0; i < keep; ++i) {
            kept += probs[i];
        }

        const float draw = next_uniform(rng) * kept;
        float accumulated = 0.0F;
        result = bb.logits_base + candidates[keep - 1];

        for (int i = 0; i < keep; ++i) {
            accumulated += probs[i];

            if (accumulated >= draw) {
                result = bb.logits_base + candidates[i];
                break;
            }
        }
    }

    return result;
}
} // namespace

generated_frames
generate_frames(synthesizer_state &state, runtime &run, std::string_view text,
                std::string_view language, std::span<const float> speaker,
                generation_limits limits,
                const std::function<bool()> &cancelled,
                const std::function<void(const std::int32_t *)> &on_frame) {
    const std::uint32_t seed = limits.seed;
    std::uint32_t frame_limit = limits.frame_limit;

    if (frame_limit == 0) {
        throw std::invalid_argument("frame_limit must be positive");
    }

    if (!speaker.empty() && speaker.size() != spk_dim) {
        throw std::invalid_argument("speaker embedding size mismatch");
    }

    if (frame_limit > static_cast<std::uint32_t>(max_frames)) {
        frame_limit = static_cast<std::uint32_t>(max_frames);
    }

    backbone &bb = state.backbone;
    const int n_embd = bb.n_embd;

    reset_generation(state, run);

    float *raw_rows = nullptr;

    const float *speaker_row = speaker.empty() ? nullptr : speaker.data();

    const int row_count = backbone_build_prompt(
        bb, state.tokens,

        prompt_text{.text = std::string(text).c_str(),
                    .language = std::string(language).c_str()},

        speaker_row, &raw_rows);

    if (row_count < 0) {
        throw std::runtime_error("failed to build the synthesis prompt");
    }

    std::unique_ptr<float[]> rows(raw_rows);

    host_pool &pool = *run.host;

    fit(pool.vocab, static_cast<std::size_t>(bb.vocab));
    fit(pool.h_state, static_cast<std::size_t>(n_embd));
    fit(pool.feedback, static_cast<std::size_t>(n_embd));
    fit(pool.pad_row, static_cast<std::size_t>(n_embd));
    fit(pool.codes, static_cast<std::size_t>(frame_limit) * codebooks);

    float *logits = pool.vocab.data();
    float *h_state = pool.h_state.data();
    float *feedback = pool.feedback.data();
    float *pad_row = pool.pad_row.data();
    std::int32_t *codes = pool.codes.data();

    int frame_count = 0;
    bool completed = false;

    try {
        weight_row(bb.token_embd, static_cast<std::uint64_t>(n_embd),
                   static_cast<std::uint64_t>(state.tokens.tts_pad), pad_row);

        if (backbone_prefill(bb, run, rows.get(), row_count,
                             prompt_prefix_rows(speaker_row), h_state,
                             logits) != 0) {
            throw std::runtime_error("backbone prefill failed");
        }

        std::uint32_t rng = seed | 1U;
        std::int32_t frame_codes[codebooks];
        const std::uint64_t generate_started = now_ms();

        while (frame_count < static_cast<int>(frame_limit)) {
            if (cancelled && cancelled()) {
                break;
            }

            const std::int32_t token =
                sample_token(pool, bb, state.sampling, codes, frame_count,
                             logits, rng, state.tokens.codec_eos);

            if (token == state.tokens.codec_eos ||
                token == static_cast<std::int32_t>(bb.tokenizer->eos_id())) {
                completed = true;
                break;
            }

            const std::int32_t code0 = token - state.tokens.codec_0;

            if (code0 < 0 || code0 >= state.predictor.n_code_vocab) {
                break;
            }

            if (predictor_step(state.predictor, run, h_state,
                               {.code0 = code0, .seed = next_random(rng)},

                               frame_codes, feedback) != 0) {
                throw std::runtime_error("code predictor failed");
            }

            std::memcpy(codes +
                            static_cast<std::size_t>(frame_count) * codebooks,
                        frame_codes, codebooks * sizeof(std::int32_t));

            frame_count += 1;

            ops::add(feedback, pad_row, n_embd, feedback);

            if (backbone_decode(bb, run, feedback, h_state, logits) != 0) {
                throw std::runtime_error("backbone decode failed");
            }

            if (on_frame) {
                on_frame(frame_codes);
            }
        }

        log_record(manotete_log_level::Info, manotete_log_stage::Generated,
                   frame_count, frame_limit,
                   static_cast<std::int64_t>(now_ms() - generate_started));

        if (frame_count == 0) {
            throw std::runtime_error("synthesis produced no frames");
        }
    } catch (...) {
        rows.reset();
        state.arena.reset();
        throw;
    }

    rows.reset();
    state.arena.reset();
    return generated_frames{codes, frame_count, completed};
}
} // namespace manotete::inference::tts
