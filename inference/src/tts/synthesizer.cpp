/* Qwen3-TTS pipeline: construction, speaker encoding and synthesis loop. */

#include "mano/inference/tts/state.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "mano/inference/log.h"

#include "mano/inference/tts/gpu_pipeline.h"
#include "mano/inference/tts/synthesizer.h"
#include "mano/inference/tts/weights.h"

namespace mano::inference::tts {

using ops::packed_weight;

namespace {

constexpr int encoder_blocks = 3;
constexpr int encoder_res2 = 7;

/** Returns the waveform handed to it on every exit path, including throws. */
class waveform_guard {
  public:
    explicit waveform_guard(float *samples) : samples_(samples) {}

    waveform_guard(const waveform_guard &) = delete;
    waveform_guard &operator=(const waveform_guard &) = delete;

    ~waveform_guard() { audio_free(samples_); }

  private:
    float *samples_;
};

/** Gives back everything the arena handed out on every exit path, including
    throws. */
class arena_guard {
  public:
    explicit arena_guard(ops::arena &memory) : memory_(memory) {}

    arena_guard(const arena_guard &) = delete;
    arena_guard &operator=(const arena_guard &) = delete;

    ~arena_guard() { memory_.reset(); }

  private:
    ops::arena &memory_;
};

void destroy_weights(packed_weight *weights, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        weight_destroy(weights[i]);
    }
}

void destroy_predictor(predictor &pred) {
    weight_destroy(pred.code_norm);

    packed_weight weights[] = {pred.embd, pred.head, pred.out_embd,
                               pred.proj_in_w, pred.proj_in_b};

    destroy_weights(weights, 5);

    for (int l = 0; l < pred.n_layer; ++l) {
        block_destroy(pred.layers[l]);
    }

    for (int l = 0; l < pred.n_layer; ++l) {
        pred.kv[l].destroy();
    }
}

void destroy_decoder(decoder &weights, persistence &state) {
    packed_weight code2wav_weights[] = {weights.quant_first_codebook,
                                        weights.quant_first_out_proj,
                                        weights.quant_rest_codebook,
                                        weights.quant_rest_out_proj,
                                        weights.pre_conv_w,
                                        weights.pre_conv_b,
                                        weights.transformer_in_proj_w,
                                        weights.transformer_in_proj_b,
                                        weights.transformer_output_norm_w,
                                        weights.transformer_out_proj_w,
                                        weights.transformer_out_proj_b,
                                        weights.dac_entry_w,
                                        weights.dac_entry_b,
                                        weights.post_snake_alpha,
                                        weights.post_snake_beta,
                                        weights.post_conv_w,
                                        weights.post_conv_b};

    destroy_weights(code2wav_weights, 17);

    for (int l = 0; l < weights.transformer_n_layer; ++l) {
        transformer_layer &layer = weights.transformer_layers[l];

        packed_weight layer_weights[] = {
            layer.ln1_w,      layer.ln2_w,    layer.attn_q_w,
            layer.attn_k_w,   layer.attn_v_w, layer.attn_out_w,
            layer.ffn_gate_w, layer.ffn_up_w, layer.ffn_down_w,
            layer.ls1_w,      layer.ls2_w};

        destroy_weights(layer_weights, 11);
    }

    for (int i = 0; i < weights.up_n_block; ++i) {
        packed_weight up_weights[] = {weights.up[i].conv_w,
                                      weights.up[i].conv_b,
                                      weights.up[i].convnext.dwconv_w,
                                      weights.up[i].convnext.dwconv_b,
                                      weights.up[i].convnext.norm_w,
                                      weights.up[i].convnext.norm_b,
                                      weights.up[i].convnext.pw1_w,
                                      weights.up[i].convnext.pw1_b,
                                      weights.up[i].convnext.pw2_w,
                                      weights.up[i].convnext.pw2_b,
                                      weights.up[i].convnext.gamma};

        destroy_weights(up_weights, 11);
    }

    for (int i = 0; i < weights.dac_n_block; ++i) {
        dac_block &block = weights.dac[i];

        packed_weight dac_weights[] = {block.act_alpha, block.act_beta,
                                       block.conv_w, block.conv_b};

        destroy_weights(dac_weights, 4);

        for (int r = 0; r < weights.dac_n_res; ++r) {
            residual_unit &res = block.res[r];

            packed_weight res_weights[] = {
                res.act1_alpha, res.act1_beta, res.conv1_w, res.conv1_b,
                res.act2_alpha, res.act2_beta, res.conv2_w, res.conv2_b};

            destroy_weights(res_weights, 8);
        }
    }

    delete[] state.pre_conv;
    state.pre_conv = nullptr;

    for (int i = 0; i < weights.up_n_block; ++i) {
        delete[] state.up_dwconv[i];
        state.up_dwconv[i] = nullptr;
    }

    delete[] state.dac_entry;
    state.dac_entry = nullptr;

    for (int i = 0; i < weights.dac_n_block; ++i) {
        delete[] state.dac_tail[i];
        state.dac_tail[i] = nullptr;

        for (int r = 0; r < weights.dac_n_res; ++r) {
            delete[] state.dac_res[i][r];
            state.dac_res[i][r] = nullptr;
        }
    }

    delete[] state.post_conv;
    state.post_conv = nullptr;

    for (int l = 0; l < weights.transformer_n_layer; ++l) {
        delete[] state.transformer_k[l];
        state.transformer_k[l] = nullptr;
        delete[] state.transformer_v[l];
        state.transformer_v[l] = nullptr;
    }
}

void destroy_speaker_encoder(speaker_encoder &enc) {
    packed_weight weights[] = {enc.conv1_w,    enc.conv1_b,    enc.conv_out_w,
                               enc.conv_out_b, enc.asp_tdnn_w, enc.asp_tdnn_b,
                               enc.asp_attn_w, enc.asp_attn_b, enc.fc_w,
                               enc.fc_b};

    destroy_weights(weights, 10);

    for (int i = 0; i < encoder_blocks; ++i) {
        speaker_encoder_block &block = enc.blocks[i];

        packed_weight block_weights[] = {block.conv_pw1_w, block.conv_pw1_b,
                                         block.conv_pw2_w, block.conv_pw2_b,
                                         block.se_conv1_w, block.se_conv1_b,
                                         block.se_conv2_w, block.se_conv2_b};

        destroy_weights(block_weights, 8);
        destroy_weights(block.res2_w, encoder_res2);
        destroy_weights(block.res2_b, encoder_res2);
    }
}

std::uint32_t next_random(std::uint32_t &state) {
    std::uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
}

float next_uniform(std::uint32_t &state) {
    return static_cast<float>(next_random(state) >> 8) / 16777216.0F;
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
            const std::int32_t id = bb.logits_base + codes[frame * codebooks];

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

/** Frame major codes produced by one generation pass. */
struct generated_frames {
    const std::int32_t *codes;
    int frame_count;
    bool completed;
};

} // namespace

struct synthesizer::impl {
    backbone backbone;
    predictor predictor;
    speaker_encoder speaker_encoder;
    decoder waveform;
    persistence waveform_state;
    ops::arena arena;
    unsigned char *arena_buffer;
    pipeline *gpu;
    sampling_config sampling;
    token_map tokens;
    host_pool host;
    prompt_cache prefix;

    runtime execution() { return runtime{&arena, gpu, &host, &prefix}; }

    void synthesize_reset(runtime &run) {
        predictor_reset(predictor, run);
        code2wav_reset(waveform, waveform_state, run);
    }

    /** Generates the acoustic frames of one utterance, optionally reporting
        every frame to `on_frame` right after it is produced. */
    generated_frames
    generate_frames(runtime &run, std::string_view text,
                    std::string_view language, std::span<const float> speaker,
                    std::uint32_t seed, std::uint32_t frame_limit,
                    const std::function<bool()> &cancelled,
                    const std::function<void(const std::int32_t *)> &on_frame) {
        if (frame_limit == 0) {
            throw std::invalid_argument("frame_limit must be positive");
        }

        if (!speaker.empty() && speaker.size() != spk_dim) {
            throw std::invalid_argument("speaker embedding size mismatch");
        }

        if (frame_limit > static_cast<std::uint32_t>(max_frames)) {
            frame_limit = static_cast<std::uint32_t>(max_frames);
        }

        auto &bb = backbone;
        const int n_embd = bb.n_embd;

        synthesize_reset(run);

        float *rows = nullptr;

        const float *speaker_row = speaker.empty() ? nullptr : speaker.data();

        const int row_count = backbone_build_prompt(
            bb, tokens, std::string(text).c_str(),
            std::string(language).c_str(), speaker_row, &rows);

        if (row_count < 0) {
            throw std::runtime_error("failed to build the synthesis prompt");
        }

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
                       static_cast<std::uint64_t>(tokens.tts_pad), pad_row);

            if (backbone_prefill(bb, run, rows, row_count,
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
                    sample_token(pool, bb, sampling, codes, frame_count, logits,
                                 rng, tokens.codec_eos);

                if (token == tokens.codec_eos ||
                    token ==
                        static_cast<std::int32_t>(bb.tokenizer->eos_id())) {
                    completed = true;
                    break;
                }

                const std::int32_t code0 = token - tokens.codec_0;

                if (code0 < 0 || code0 >= predictor.n_code_vocab) {
                    break;
                }

                if (predictor_step(predictor, run, h_state, code0,
                                   next_random(rng), frame_codes,
                                   feedback) != 0) {
                    throw std::runtime_error("code predictor failed");
                }

                std::memcpy(codes + static_cast<std::size_t>(frame_count) *
                                        codebooks,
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

            log_record(mano_log_level::Info, mano_log_stage::Generated,
                       frame_count, frame_limit,
                       static_cast<std::int64_t>(now_ms() - generate_started));

            if (frame_count == 0) {
                throw std::runtime_error("synthesis produced no frames");
            }
        } catch (...) {
            delete[] rows;
            arena.reset();
            throw;
        }

        delete[] rows;
        arena.reset();
        return generated_frames{codes, frame_count, completed};
    }

    /** Releases every allocation owned by the instance. */
    void cleanup() {
        detach(gpu);
        destroy_predictor(predictor);
        destroy_decoder(waveform, waveform_state);
        destroy_speaker_encoder(speaker_encoder);
        backbone_destroy(backbone);
        delete[] arena_buffer;
        arena_buffer = nullptr;
    }
};

synthesizer::synthesizer(const std::string &backbone_path,
                         const std::string &mmproj_path)
    : impl_(std::make_unique<impl>()) {
    try {
        backbone_load(impl_->backbone, impl_->sampling, backbone_path.c_str());

        mmproj_load(impl_->backbone, impl_->predictor, impl_->waveform,
                    impl_->speaker_encoder, impl_->tokens, mmproj_path.c_str());

        impl_->arena_buffer = new unsigned char[arena_bytes];
    } catch (...) {
        impl_->cleanup();
        throw;
    }

    impl_->arena = ops::arena(impl_->arena_buffer, arena_bytes);
    runtime run = impl_->execution();
    predictor_reset(impl_->predictor, run);
    code2wav_reset(impl_->waveform, impl_->waveform_state, run);
}

synthesizer::~synthesizer() { impl_->cleanup(); }

std::int32_t synthesizer::sample_rate() const { return pcm_sample_rate; }

std::int32_t synthesizer::vocab_size() const { return impl_->backbone.vocab; }

std::vector<float> synthesizer::encode_speaker(std::span<const std::byte> wav) {
    float *samples = nullptr;
    int sample_count = 0;

    if (audio_load(wav.data(), wav.size(), &samples, &sample_count) != 0) {
        throw std::runtime_error("failed to decode the speaker waveform");
    }

    const waveform_guard owned_samples(samples);
    const arena_guard owned_arena(impl_->arena);

    std::vector<float> embd(spk_dim);
    impl_->arena.reset();

    const int result = speaker_encoder_run(impl_->speaker_encoder, impl_->arena,
                                           samples, sample_count, embd.data());

    if (result != 0) {
        throw std::runtime_error("speaker encoding failed");
    }

    return embd;
}

synthesis synthesizer::synthesize(std::string_view text,
                                  std::string_view language,
                                  std::span<const float> speaker,
                                  std::uint32_t seed, std::uint32_t frame_limit,
                                  const std::function<bool()> &cancelled) {
    runtime run = impl_->execution();
    const arena_guard owned_arena(impl_->arena);

    const generated_frames generated = impl_->generate_frames(
        run, text, language, speaker, seed, frame_limit, cancelled, {});

    const int frame_count = generated.frame_count;

    fit(impl_->host.group, static_cast<std::size_t>(frame_count) * codebooks);
    std::int32_t *group = impl_->host.group.data();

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

    if (code2wav_decode(impl_->waveform, impl_->waveform_state, run, group,
                        frame_count, out.samples.data()) != 0) {
        throw std::runtime_error("waveform decoding failed");
    }

    log_record(mano_log_level::Info, mano_log_stage::WaveformDecoded,
               static_cast<std::int64_t>(now_ms() - wave_started));

    return out;
}

bool synthesizer::synthesize_stream(
    std::string_view text, std::string_view language,
    std::span<const float> speaker, std::uint32_t seed,
    std::uint32_t frame_limit, const std::function<bool()> &cancelled,
    const std::function<void(const float *, std::size_t, std::int32_t)>
        &on_chunk) {
    runtime run = impl_->execution();
    const arena_guard owned_arena(impl_->arena);

    const bool keep_waveform = std::getenv("MANO_WAVE_PARITY") != nullptr &&
                               impl_->gpu != nullptr &&
                               impl_->gpu->waveform != nullptr;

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

        if (code2wav_decode(impl_->waveform, impl_->waveform_state, run,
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

    const generated_frames generated = impl_->generate_frames(
        run, text, language, speaker, seed, frame_limit, cancelled,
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

    log_record(mano_log_level::Info, mano_log_stage::WaveformDecoded,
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

std::vector<float> synthesizer::prompt_logits(std::string_view text,
                                              std::string_view language,
                                              std::span<const float> speaker) {
    if (!speaker.empty() && speaker.size() != spk_dim) {
        throw std::invalid_argument("speaker embedding size mismatch");
    }

    runtime run = impl_->execution();
    predictor_reset(impl_->predictor, run);
    std::vector<float> logits(static_cast<std::size_t>(impl_->backbone.vocab));

    if (backbone_prompt_logits(
            impl_->backbone, run, impl_->tokens, std::string(text).c_str(),
            std::string(language).c_str(),
            speaker.empty() ? nullptr : speaker.data(), logits.data()) != 0) {
        throw std::runtime_error("prompt logits failed");
    }

    return logits;
}

std::vector<float> synthesizer::forced_audio(std::string_view text,
                                             std::string_view language,
                                             std::span<const float> speaker,
                                             const std::int32_t *codes,
                                             std::size_t frame_count) {
    if (codes == nullptr || frame_count == 0 ||
        frame_count > static_cast<std::size_t>(max_frames)) {
        throw std::invalid_argument("invalid forced audio codes");
    }

    if (!speaker.empty() && speaker.size() != spk_dim) {
        throw std::invalid_argument("speaker embedding size mismatch");
    }

    runtime run = impl_->execution();
    impl_->synthesize_reset(run);
    float *rows = nullptr;

    const float *speaker_row = speaker.empty() ? nullptr : speaker.data();

    const int row_count = backbone_build_prompt(
        impl_->backbone, impl_->tokens, std::string(text).c_str(),
        std::string(language).c_str(), speaker_row, &rows);

    if (row_count < 0) {
        throw std::runtime_error("failed to build the synthesis prompt");
    }

    std::vector<float> out;

    try {
        std::vector<float> h_state(
            static_cast<std::size_t>(impl_->backbone.n_embd));

        if (backbone_prefill(impl_->backbone, run, rows, row_count,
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

        if (code2wav_decode(impl_->waveform, impl_->waveform_state, run,
                            group.data(), static_cast<int>(frame_count),
                            out.data()) != 0) {
            throw std::runtime_error("waveform decoding failed");
        }
    } catch (...) {
        delete[] rows;
        impl_->arena.reset();
        throw;
    }

    delete[] rows;
    impl_->arena.reset();
    return out;
}

bool synthesizer::gpu_attach(gpu::device &device, std::size_t budget_bytes) {
    return attach(impl_->gpu, device, impl_->backbone, impl_->predictor,
                  impl_->waveform, budget_bytes);
}

void synthesizer::gpu_detach() { detach(impl_->gpu); }

} // namespace mano::inference::tts
