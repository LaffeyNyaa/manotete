#include "mano/inference/tts/synthesizer.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "mano/inference/log.h"
#include "mano/inference/ops/tensor.h"
#include "mano/inference/ops/weights.h"

#include "mano/inference/tts/gpu_pipeline.h"
#include "mano/inference/tts/state.h"
#include "mano/inference/tts/synthesizer_state.h"
#include "mano/inference/tts/weights.h"

namespace mano::inference::tts {

using ops::packed_weight;

namespace {

constexpr int encoder_blocks = 3;
constexpr int encoder_res2 = 7;

/** Frees the waveform on every exit path, including throws. */
class waveform_guard {
  public:
    explicit waveform_guard(float *samples) : samples_(samples) {}

    waveform_guard(const waveform_guard &) = delete;
    waveform_guard &operator=(const waveform_guard &) = delete;

    ~waveform_guard() { audio_free(samples_); }

  private:
    float *samples_;
};

/** Releases the scratch blocks on every exit path, including throws. */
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

void cleanup(synthesizer_state &state) {
    detach(state.gpu);
    destroy_predictor(state.predictor);
    destroy_decoder(state.waveform, state.waveform_state);
    destroy_speaker_encoder(state.speaker_encoder);
    backbone_destroy(state.backbone);
    delete[] state.arena_buffer;
    state.arena_buffer = nullptr;
}

} // namespace

struct synthesizer::impl : synthesizer_state {};

synthesizer::synthesizer(const std::string &backbone_path,
                         const std::string &mmproj_path)
    : impl_(std::make_unique<impl>()) {
    try {
        backbone_load(impl_->backbone, impl_->sampling, backbone_path.c_str());

        mmproj_load(impl_->backbone, impl_->predictor, impl_->waveform,
                    impl_->speaker_encoder, impl_->tokens, mmproj_path.c_str());

        impl_->arena_buffer = new unsigned char[arena_bytes];
    } catch (...) {
        cleanup(*impl_);
        throw;
    }

    impl_->arena = ops::arena(impl_->arena_buffer, arena_bytes);
    runtime run = execution(*impl_);
    reset_generation(*impl_, run);
}

synthesizer::~synthesizer() { cleanup(*impl_); }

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
    runtime run = execution(*impl_);
    const arena_guard owned_arena(impl_->arena);

    const generated_frames generated = generate_frames(
        *impl_, run, text, language, speaker, seed, frame_limit, cancelled, {});

    return decode_utterance(*impl_, run, generated);
}

bool synthesizer::synthesize_stream(
    std::string_view text, std::string_view language,
    std::span<const float> speaker, std::uint32_t seed,
    std::uint32_t frame_limit, const std::function<bool()> &cancelled,
    const std::function<void(const float *, std::size_t, std::int32_t)>
        &on_chunk) {
    runtime run = execution(*impl_);
    const arena_guard owned_arena(impl_->arena);

    return decode_utterance_stream(*impl_, run, text, language, speaker, seed,
                                   frame_limit, cancelled, on_chunk);
}

std::vector<float> synthesizer::prompt_logits(std::string_view text,
                                              std::string_view language,
                                              std::span<const float> speaker) {
    runtime run = execution(*impl_);

    return prompt_forward_logits(*impl_, run, text, language, speaker);
}

std::vector<float> synthesizer::forced_audio(std::string_view text,
                                             std::string_view language,
                                             std::span<const float> speaker,
                                             const std::int32_t *codes,
                                             std::size_t frame_count) {
    runtime run = execution(*impl_);

    return forced_waveform(*impl_, run, text, language, speaker, codes,
                           frame_count);
}

bool synthesizer::gpu_attach(gpu::device &device, std::size_t budget_bytes) {
    return attach(impl_->gpu, device, impl_->backbone, impl_->predictor,
                  impl_->waveform, budget_bytes);
}

void synthesizer::gpu_detach() { detach(impl_->gpu); }

} // namespace mano::inference::tts
