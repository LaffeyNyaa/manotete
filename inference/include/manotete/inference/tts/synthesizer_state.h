#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/prompt_cache.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/synthesizer.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {

/** State one loaded synthesizer owns. The class pimpl derives from it so the
    generation and decoding passes live in their own translation units while
    the pimpl itself stays defined in a single one. */
struct synthesizer_state {
    struct backbone backbone;
    struct predictor predictor;
    struct speaker_encoder speaker_encoder;
    decoder waveform;
    persistence waveform_state;
    ops::arena arena;
    unsigned char *arena_buffer;
    pipeline *gpu;
    sampling_config sampling;
    token_map tokens;
    host_pool host;
    prompt_cache prefix;
};

inline runtime execution(synthesizer_state &state) {
    return runtime{&state.arena, state.gpu, &state.host, &state.prefix};
}

/** Frame major acoustic codes from one generation pass, owned by its pool. */
struct generated_frames {
    const std::int32_t *codes;
    int frame_count;
    bool completed;
};

/** Clears the predictor and waveform caches so an utterance starts at zero. */
inline void reset_generation(synthesizer_state &state, runtime &run) {
    predictor_reset(state.predictor, run);
    code2wav_reset(state.waveform, state.waveform_state, run);
}

/** Generates the acoustic frames of one utterance, reporting every frame to
    `on_frame` right after it is produced when the callback is set. */
generated_frames
generate_frames(synthesizer_state &state, runtime &run, std::string_view text,
                std::string_view language, std::span<const float> speaker,
                std::uint32_t seed, std::uint32_t frame_limit,
                const std::function<bool()> &cancelled,
                const std::function<void(const std::int32_t *)> &on_frame);

/** Decodes the generated frames of one utterance into PCM. */
synthesis decode_utterance(synthesizer_state &state, runtime &run,
                           const generated_frames &generated);

/** Generates and decodes one utterance chunk by chunk, handing every decoded
    chunk to `on_chunk` before the next frames are generated. */
bool decode_utterance_stream(
    synthesizer_state &state, runtime &run, std::string_view text,
    std::string_view language, std::span<const float> speaker,
    std::uint32_t seed, std::uint32_t frame_limit,
    const std::function<bool()> &cancelled,
    const std::function<void(const float *, std::size_t, std::int32_t)>
        &on_chunk);

/** Test helper: logits after the full prompt forward pass. */
std::vector<float> prompt_forward_logits(synthesizer_state &state, runtime &run,
                                         std::string_view text,
                                         std::string_view language,
                                         std::span<const float> speaker);

/** Test helper: reproduces the waveform of fixed code tokens. */
std::vector<float>
forced_waveform(synthesizer_state &state, runtime &run, std::string_view text,
                std::string_view language, std::span<const float> speaker,
                const std::int32_t *codes, std::size_t frame_count);

} // namespace manotete::inference::tts
