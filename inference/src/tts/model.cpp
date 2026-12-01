/* Weight loading for the backbone, predictor, waveform decoder and speaker
 * encoder archives. */

#include "mano/inference/tts/state.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

#include "mano/inference/cancel.h"
#include "mano/inference/log.h"

namespace mano::inference::tts {

using model::transformer_block;
using ops::packed_weight;

namespace {

constexpr std::size_t vocab_cancel_stride = 8192;
constexpr int layer_cancel_stride = 2;

void load_i32(model::gguf &ctx, const char *key, int &out, int fallback) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);
    out = value ? static_cast<int>(*value) : fallback;
}

int special_token(const backbone &bb, const char *piece, std::int32_t &out) {
    const std::uint32_t vocab = bb.tokenizer->vocab_size();

    for (std::uint32_t id = 0; id < vocab; ++id) {
        if (id % vocab_cancel_stride == 0) {
            check_cancelled();
        }

        if (bb.tokenizer->token_text(id) == piece) {
            out = static_cast<std::int32_t>(id);
            return 0;
        }
    }

    return -1;
}

constexpr std::size_t block_weight_count = 9;

const char *const backbone_parts[] = {
    "blk.%d.attn_norm.weight",   "blk.%d.attn_q.weight",
    "blk.%d.attn_k.weight",      "blk.%d.attn_v.weight",
    "blk.%d.attn_output.weight", "blk.%d.ffn_norm.weight",
    "blk.%d.ffn_gate.weight",    "blk.%d.ffn_up.weight",
    "blk.%d.ffn_down.weight",
};

const char *const predictor_parts[] = {
    "a.gen.code.blk.%d.ln1.weight",      "a.gen.code.blk.%d.attn_q.weight",
    "a.gen.code.blk.%d.attn_k.weight",   "a.gen.code.blk.%d.attn_v.weight",
    "a.gen.code.blk.%d.attn_out.weight", "a.gen.code.blk.%d.ln2.weight",
    "a.gen.code.blk.%d.ffn_gate.weight", "a.gen.code.blk.%d.ffn_up.weight",
    "a.gen.code.blk.%d.ffn_down.weight",
};

static_assert(sizeof(backbone_parts) / sizeof(backbone_parts[0]) ==
                  block_weight_count,
              "backbone block parts and weights must match");

static_assert(sizeof(predictor_parts) / sizeof(predictor_parts[0]) ==
                  block_weight_count,
              "predictor block parts and weights must match");

void load_block(model::gguf &ctx, const char *const *parts,
                const char *q_norm_part, const char *k_norm_part,
                transformer_block &layer, int index) {
    packed_weight *const weights[] = {
        &layer.attn_norm, &layer.attn_q,      &layer.attn_k,
        &layer.attn_v,    &layer.attn_output, &layer.ffn_norm,
        &layer.ffn_gate,  &layer.ffn_up,      &layer.ffn_down};

    std::array<char, 96> buffer{};

    for (std::size_t p = 0; p < block_weight_count; ++p) {
        std::snprintf(buffer.data(), buffer.size(), parts[p], index);
        weight_load(ctx, buffer.data(), *weights[p]);
    }

    std::snprintf(buffer.data(), buffer.size(), q_norm_part, index);
    layer.attn_q_norm = float_load(ctx, buffer.data());

    std::snprintf(buffer.data(), buffer.size(), k_norm_part, index);
    layer.attn_k_norm = float_load(ctx, buffer.data());
}

void load_backbone_weights(backbone &bb, model::gguf &ctx) {
    weight_load(ctx, "token_embd.weight", bb.token_embd);
    weight_load(ctx, "output_norm.weight", bb.output_norm);
    weight_load(ctx, "output.weight", bb.output);
    bb.layers = new transformer_block[static_cast<std::size_t>(bb.n_layer)]();
    bb.kv = new ops::kv_cache[static_cast<std::size_t>(bb.n_layer)]();

    for (int i = 0; i < bb.n_layer; ++i) {
        if (i % layer_cancel_stride == 0) {
            check_cancelled();
        }

        load_block(ctx, backbone_parts, "blk.%d.attn_q_norm.weight",
                   "blk.%d.attn_k_norm.weight", bb.layers[i], i);

        if (bb.kv[i].init(bb.n_head_kv, kv_capacity, bb.head_dim) != 0) {
            throw std::bad_alloc();
        }
    }
}

void load_predictor(predictor &pred, model::gguf &ctx) {
    weight_load(ctx, "a.gen.code.output_norm.weight", pred.code_norm);
    weight_load(ctx, "a.gen.code.embd.weight", pred.embd);
    weight_load(ctx, "a.gen.code.head.weight", pred.head);
    weight_load(ctx, "a.gen.code.out_embd.weight", pred.out_embd);

    if (ctx.find_tensor("a.gen.code.proj_in.weight")) {
        weight_load(ctx, "a.gen.code.proj_in.weight", pred.proj_in_w);
        weight_load(ctx, "a.gen.code.proj_in.bias", pred.proj_in_b);
    }

    for (int i = 0; i < pred.n_layer; ++i) {
        check_cancelled();

        load_block(ctx, predictor_parts, "a.gen.code.blk.%d.attn_q_norm.weight",
                   "a.gen.code.blk.%d.attn_k_norm.weight", pred.layers[i], i);

        if (pred.kv[i].init(pred.n_head_kv, codebooks + 1, pred.head_dim) !=
            0) {
            throw std::bad_alloc();
        }
    }
}

void load_convnext(model::gguf &ctx, const char *prefix,
                   conv_next_block &block) {
    static const char *const parts[] = {
        ".dwconv.weight", ".dwconv.bias", ".norm.weight",
        ".norm.bias",     ".pw1.weight",  ".pw1.bias",
        ".pw2.weight",    ".pw2.bias",    ".gamma",
    };

    packed_weight *const weights[] = {
        &block.dwconv_w, &block.dwconv_b, &block.norm_w,
        &block.norm_b,   &block.pw1_w,    &block.pw1_b,
        &block.pw2_w,    &block.pw2_b,    &block.gamma,
    };

    for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
        std::array<char, 128> name{};
        std::snprintf(name.data(), name.size(), "%s%s", prefix, parts[p]);
        weight_load(ctx, name.data(), *weights[p]);
    }
}

void load_decoder(decoder &weights, model::gguf &ctx) {
    weight_load(ctx, "a.gen.wav.quant.first.codebook.weight",
                weights.quant_first_codebook);

    weight_load(ctx, "a.gen.wav.quant.first.out_proj.weight",
                weights.quant_first_out_proj);

    weight_load(ctx, "a.gen.wav.quant.rest.codebook.weight",
                weights.quant_rest_codebook);

    weight_load(ctx, "a.gen.wav.quant.rest.out_proj.weight",
                weights.quant_rest_out_proj);

    weight_load(ctx, "a.gen.wav.pre_conv.weight", weights.pre_conv_w);
    weight_load(ctx, "a.gen.wav.pre_conv.bias", weights.pre_conv_b);

    weight_load(ctx, "a.gen.wav.tfm.in_proj.weight",
                weights.transformer_in_proj_w);

    weight_load(ctx, "a.gen.wav.tfm.in_proj.bias",
                weights.transformer_in_proj_b);

    for (int i = 0; i < weights.transformer_n_layer; ++i) {
        check_cancelled();

        transformer_layer &layer = weights.transformer_layers[i];
        std::array<char, 128> name{};

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.tfm.blk.%d.ln1.weight", i);

        weight_load(ctx, name.data(), layer.ln1_w);

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.tfm.blk.%d.ln2.weight", i);

        weight_load(ctx, name.data(), layer.ln2_w);

        static const char *const parts[] = {
            ".attn_q.weight",   ".attn_k.weight",   ".attn_v.weight",
            ".attn_out.weight", ".ffn_gate.weight", ".ffn_up.weight",
            ".ffn_down.weight", ".ls1.weight",      ".ls2.weight",
        };

        packed_weight *const layer_weights[] = {
            &layer.attn_q_w,   &layer.attn_k_w,   &layer.attn_v_w,
            &layer.attn_out_w, &layer.ffn_gate_w, &layer.ffn_up_w,
            &layer.ffn_down_w, &layer.ls1_w,      &layer.ls2_w,
        };

        for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
            std::snprintf(name.data(), name.size(), "a.gen.wav.tfm.blk.%d%s", i,
                          parts[p]);

            weight_load(ctx, name.data(), *layer_weights[p]);
        }
    }

    weight_load(ctx, "a.gen.wav.tfm.output_norm.weight",
                weights.transformer_output_norm_w);

    weight_load(ctx, "a.gen.wav.tfm.out_proj.weight",
                weights.transformer_out_proj_w);

    weight_load(ctx, "a.gen.wav.tfm.out_proj.bias",
                weights.transformer_out_proj_b);

    for (int i = 0; i < weights.up_n_block; ++i) {
        check_cancelled();

        std::array<char, 128> name{};

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.up.blk.%d.conv.weight", i);

        weight_load(ctx, name.data(), weights.up[i].conv_w);

        std::snprintf(name.data(), name.size(), "a.gen.wav.up.blk.%d.conv.bias",
                      i);

        weight_load(ctx, name.data(), weights.up[i].conv_b);
        std::snprintf(name.data(), name.size(), "a.gen.wav.up.blk.%d", i);
        load_convnext(ctx, name.data(), weights.up[i].convnext);
    }

    weight_load(ctx, "a.gen.wav.dac.entry.weight", weights.dac_entry_w);
    weight_load(ctx, "a.gen.wav.dac.entry.bias", weights.dac_entry_b);

    for (int i = 0; i < weights.dac_n_block; ++i) {
        check_cancelled();

        dac_block &block = weights.dac[i];
        std::array<char, 128> name{};

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.dac.blk.%d.snake.alpha", i);

        weight_load(ctx, name.data(), block.act_alpha);

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.dac.blk.%d.snake.beta", i);

        weight_load(ctx, name.data(), block.act_beta);

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.dac.blk.%d.conv.weight", i);

        weight_load(ctx, name.data(), block.conv_w);

        std::snprintf(name.data(), name.size(),
                      "a.gen.wav.dac.blk.%d.conv.bias", i);

        weight_load(ctx, name.data(), block.conv_b);

        for (int r = 0; r < weights.dac_n_res; ++r) {
            residual_unit &res = block.res[r];

            static const char *const parts[] = {
                ".act1.alpha", ".act1.beta", ".conv1.weight", ".conv1.bias",
                ".act2.alpha", ".act2.beta", ".conv2.weight", ".conv2.bias",
            };

            packed_weight *const res_weights[] = {
                &res.act1_alpha, &res.act1_beta, &res.conv1_w, &res.conv1_b,
                &res.act2_alpha, &res.act2_beta, &res.conv2_w, &res.conv2_b,
            };

            for (std::size_t p = 0; p < sizeof(parts) / sizeof(parts[0]); ++p) {
                std::snprintf(name.data(), name.size(),
                              "a.gen.wav.dac.blk.%d.res.%d%s", i, r, parts[p]);

                weight_load(ctx, name.data(), *res_weights[p]);
            }
        }
    }

    weight_load(ctx, "a.gen.wav.dac.post_snake.alpha",
                weights.post_snake_alpha);

    weight_load(ctx, "a.gen.wav.dac.post_snake.beta", weights.post_snake_beta);

    weight_load(ctx, "a.gen.wav.dac.post_conv.weight", weights.post_conv_w);

    weight_load(ctx, "a.gen.wav.dac.post_conv.bias", weights.post_conv_b);
}

void load_speaker_encoder(speaker_encoder &spk, model::gguf &ctx) {
    weight_load(ctx, "a.conv1d.0.weight", spk.conv1_w);
    weight_load(ctx, "a.conv1d.0.bias", spk.conv1_b);

    for (int i = 0; i < 3; ++i) {
        check_cancelled();

        speaker_encoder_block &block = spk.blocks[i];
        std::array<char, 96> name{};

        std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw1.weight",
                      i + 1);

        weight_load(ctx, name.data(), block.conv_pw1_w);

        std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw1.bias",
                      i + 1);

        weight_load(ctx, name.data(), block.conv_pw1_b);

        for (int r = 0; r < 7; ++r) {
            std::snprintf(name.data(), name.size(), "a.blk.%d.res2.%d.weight",
                          i + 1, r);

            weight_load(ctx, name.data(), block.res2_w[r]);

            std::snprintf(name.data(), name.size(), "a.blk.%d.res2.%d.bias",
                          i + 1, r);

            weight_load(ctx, name.data(), block.res2_b[r]);
        }

        std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw2.weight",
                      i + 1);

        weight_load(ctx, name.data(), block.conv_pw2_w);

        std::snprintf(name.data(), name.size(), "a.blk.%d.conv_pw2.bias",
                      i + 1);

        weight_load(ctx, name.data(), block.conv_pw2_b);

        std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv1.weight",
                      i + 1);

        weight_load(ctx, name.data(), block.se_conv1_w);

        std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv1.bias",
                      i + 1);

        weight_load(ctx, name.data(), block.se_conv1_b);

        std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv2.weight",
                      i + 1);

        weight_load(ctx, name.data(), block.se_conv2_w);

        std::snprintf(name.data(), name.size(), "a.blk.%d.se_conv2.bias",
                      i + 1);

        weight_load(ctx, name.data(), block.se_conv2_b);
    }

    weight_load(ctx, "a.conv_out.weight", spk.conv_out_w);
    weight_load(ctx, "a.conv_out.bias", spk.conv_out_b);
    weight_load(ctx, "a.asp_tdnn.weight", spk.asp_tdnn_w);
    weight_load(ctx, "a.asp_tdnn.bias", spk.asp_tdnn_b);
    weight_load(ctx, "a.asp_attn.weight", spk.asp_attn_w);
    weight_load(ctx, "a.asp_attn.bias", spk.asp_attn_b);
    weight_load(ctx, "mm.a.fc.weight", spk.fc_w);
    weight_load(ctx, "mm.a.fc.bias", spk.fc_b);
}

} // namespace

void backbone_load(backbone &bb, sampling_config &sampling, const char *path) {
    log_record(mano_log_level::Info, mano_log_stage::BackboneParsing, path);
    bb.gguf = new model::gguf(path);
    model::gguf &ctx = *bb.gguf;
    check_cancelled();
    load_i32(ctx, "qwen3tts.block_count", bb.n_layer, 28);
    load_i32(ctx, "qwen3tts.embedding_length", bb.n_embd, 1024);
    load_i32(ctx, "qwen3tts.attention.head_count", bb.n_head, 16);
    load_i32(ctx, "qwen3tts.attention.head_count_kv", bb.n_head_kv, 8);
    load_i32(ctx, "qwen3tts.attention.key_length", bb.head_dim, 128);
    load_i32(ctx, "qwen3tts.feed_forward_length", bb.n_ff, 3072);

    if (bb.n_layer <= 0 || bb.n_embd <= 0 || bb.n_ff <= 0 || bb.n_head <= 0 ||
        bb.n_head_kv <= 0 || bb.head_dim <= 0 ||
        bb.n_head % bb.n_head_kv != 0) {
        throw std::runtime_error("invalid backbone attention dimensions");
    }

    float eps = 1e-6F;
    float rope_base = 1000000.0F;

    if (const std::optional<float> eps_value =
            ctx.get_f32("qwen3tts.attention.layer_norm_rms_epsilon")) {
        eps = *eps_value;
    }

    if (const std::optional<float> rope_value =
            ctx.get_f32("qwen3tts.rope.freq_base")) {
        rope_base = *rope_value;
    }

    bb.eps = eps;
    bb.rope_base = rope_base;
    bb.vocab = 155008;
    bb.logits_base = bb.vocab - 3072;

    if (const std::optional<std::uint32_t> vocab_size =
            ctx.get_u32("qwen3tts.vocab_size")) {
        bb.vocab = static_cast<int>(*vocab_size);
    }

    try {
        bb.tokenizer = new text::tokenizer(path);
    } catch (...) {
        throw std::runtime_error("failed to load the backbone tokenizer");
    }

    sampling.top_k = 50;
    sampling.top_p = 1.0F;
    sampling.temperature = 0.9F;
    sampling.penalty_repeat = 1.05F;

    if (const std::optional<std::int32_t> top_k =
            ctx.get_i32("general.sampling.top_k")) {
        sampling.top_k = *top_k;
    }

    if (const std::optional<float> top_p =
            ctx.get_f32("general.sampling.top_p")) {
        sampling.top_p = *top_p;
    }

    if (const std::optional<float> temp =
            ctx.get_f32("general.sampling.temp")) {
        sampling.temperature = *temp;
    }

    if (const std::optional<float> penalty =
            ctx.get_f32("general.sampling.penalty_repeat")) {
        sampling.penalty_repeat = *penalty;
    }

    load_backbone_weights(bb, ctx);

    log_record(mano_log_level::Info, mano_log_stage::BackboneLayersLoaded,
               bb.n_layer);

    delete bb.gguf;
    bb.gguf = nullptr;
}

void mmproj_load(const backbone &bb, predictor &pred, decoder &weights,
                 speaker_encoder &spk, token_map &tokens, const char *path) {
    log_record(mano_log_level::Info, mano_log_stage::MmprojParsing, path);
    model::gguf ctx(path);
    check_cancelled();
    pred.n_layer = 5;
    pred.n_embd = bb.n_embd;
    pred.n_head = 16;
    pred.n_head_kv = 8;
    pred.head_dim = 128;
    pred.n_ff = bb.n_ff;
    pred.n_code_vocab = 2048;
    pred.eps = 1e-6F;
    pred.rope_base = 1000000.0F;
    load_predictor(pred, ctx);
    log_record(mano_log_level::Info, mano_log_stage::PredictorWeightsLoaded);
    weights.transformer_n_layer = 8;
    weights.transformer_n_embd = 512;
    weights.transformer_n_head = 16;
    weights.transformer_n_head_kv = 16;
    weights.transformer_head_dim = 64;
    weights.transformer_ffn = 1024;
    weights.transformer_swa = 72;
    weights.transformer_eps = 1e-5F;
    weights.transformer_rope_base = 10000.0F;
    weights.up_n_block = 2;
    weights.dac_n_block = 4;
    weights.dac_n_res = 3;
    weights.dac_out_channels[0] = 768;
    weights.dac_out_channels[1] = 384;
    weights.dac_out_channels[2] = 192;
    weights.dac_out_channels[3] = 96;
    weights.dac_strides[0] = 8;
    weights.dac_strides[1] = 5;
    weights.dac_strides[2] = 4;
    weights.dac_strides[3] = 3;
    weights.dac_kernels[0] = 16;
    weights.dac_kernels[1] = 10;
    weights.dac_kernels[2] = 8;
    weights.dac_kernels[3] = 6;
    weights.dac_in_channels = 1024;
    load_decoder(weights, ctx);
    log_record(mano_log_level::Info, mano_log_stage::DecoderWeightsLoaded);
    load_speaker_encoder(spk, ctx);
    log_record(mano_log_level::Info, mano_log_stage::EncoderWeightsLoaded);
    check_cancelled();

    static const char *const pieces[] = {
        "<|codec_0|>",
        "<|codec_bos|>",
        "<|codec_eos_token|>",
        "<|codec_pad|>",
        "<|codec_think|>",
        "<|codec_think_bos|>",
        "<|codec_think_eos|>",
        "<tts_pad>",
        "<tts_text_bos>",
        "<tts_text_eod>",
        "<|codec_language_chinese|>",
        "<|codec_language_english|>",
        "<|codec_language_french|>",
        "<|codec_language_german|>",
        "<|codec_language_italian|>",
        "<|codec_language_japanese|>",
        "<|codec_language_korean|>",
        "<|codec_language_portuguese|>",
        "<|codec_language_russian|>",
        "<|codec_language_spanish|>",
    };

    std::int32_t *const slots[] = {
        &tokens.codec_0,         &tokens.codec_bos,    &tokens.codec_eos,
        &tokens.codec_pad,       &tokens.codec_think,  &tokens.codec_think_bos,
        &tokens.codec_think_eos, &tokens.tts_pad,      &tokens.tts_bos,
        &tokens.tts_eos,         &tokens.lang_chinese, &tokens.lang_english,
        &tokens.lang_french,     &tokens.lang_german,  &tokens.lang_italian,
        &tokens.lang_japanese,   &tokens.lang_korean,  &tokens.lang_portuguese,
        &tokens.lang_russian,    &tokens.lang_spanish,
    };

    for (std::size_t i = 0; i < sizeof(pieces) / sizeof(pieces[0]); ++i) {
        if (special_token(bb, pieces[i], *slots[i]) != 0) {
            throw std::runtime_error(std::string("missing special token ") +
                                     pieces[i]);
        }
    }
}

void block_destroy(transformer_block &layer) {
    packed_weight *const weights[] = {
        &layer.attn_norm, &layer.attn_q,      &layer.attn_k,
        &layer.attn_v,    &layer.attn_output, &layer.ffn_norm,
        &layer.ffn_gate,  &layer.ffn_up,      &layer.ffn_down};

    for (std::size_t p = 0; p < block_weight_count; ++p) {
        weight_destroy(*weights[p]);
    }

    delete[] layer.attn_q_norm;
    layer.attn_q_norm = nullptr;
    delete[] layer.attn_k_norm;
    layer.attn_k_norm = nullptr;
}

void backbone_destroy(backbone &bb) {
    if (bb.kv != nullptr) {
        for (int i = 0; i < bb.n_layer; ++i) {
            bb.kv[i].destroy();
        }
    }

    delete[] bb.kv;
    bb.kv = nullptr;

    if (bb.layers != nullptr) {
        for (int i = 0; i < bb.n_layer; ++i) {
            block_destroy(bb.layers[i]);
        }
    }

    delete[] bb.layers;
    bb.layers = nullptr;
    weight_destroy(bb.token_embd);
    weight_destroy(bb.output_norm);
    weight_destroy(bb.output);
    delete bb.tokenizer;
    bb.tokenizer = nullptr;
    delete bb.gguf;
    bb.gguf = nullptr;
}

} // namespace mano::inference::tts
