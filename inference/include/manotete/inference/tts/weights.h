#pragma once

#include <cstdint>
#include <memory>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/text/tokenizer.h"

namespace manotete::inference::tts {

struct backbone {
    std::unique_ptr<model::gguf> gguf;
    std::unique_ptr<text::tokenizer> tokenizer;
    ops::packed_weight token_embd;
    ops::packed_weight output_norm;
    ops::packed_weight output;
    std::unique_ptr<model::transformer_block[]> layers;
    int n_layer;
    int n_embd;
    int n_head;
    int n_head_kv;
    int head_dim;
    int n_ff;
    int vocab;
    int logits_base;
    float eps;
    float rope_base;
    std::unique_ptr<ops::kv_cache[]> kv;

    /** Position the next decode step runs at; prompt rows start at zero. */
    int pos;
};

struct predictor {
    ops::packed_weight code_norm;
    ops::packed_weight embd;
    ops::packed_weight head;
    ops::packed_weight out_embd;
    ops::packed_weight proj_in_w;
    ops::packed_weight proj_in_b;
    model::transformer_block layers[5];
    ops::kv_cache kv[5];
    int n_layer;
    int n_embd;
    int n_head;
    int n_head_kv;
    int head_dim;
    int n_ff;
    int n_code_vocab;
    float eps;
    float rope_base;
};

struct conv_next_block {
    ops::packed_weight dwconv_w;
    ops::packed_weight dwconv_b;
    ops::packed_weight norm_w;
    ops::packed_weight norm_b;
    ops::packed_weight pw1_w;
    ops::packed_weight pw1_b;
    ops::packed_weight pw2_w;
    ops::packed_weight pw2_b;
    ops::packed_weight gamma;
};

/** Transformer layer of the waveform decoder. */
struct transformer_layer {
    ops::packed_weight ln1_w;
    ops::packed_weight ln2_w;
    ops::packed_weight attn_q_w;
    ops::packed_weight attn_k_w;
    ops::packed_weight attn_v_w;
    ops::packed_weight attn_out_w;
    ops::packed_weight ffn_gate_w;
    ops::packed_weight ffn_up_w;
    ops::packed_weight ffn_down_w;
    ops::packed_weight ls1_w;
    ops::packed_weight ls2_w;
};

/** Dilated residual unit of one DAC block. */
struct residual_unit {
    ops::packed_weight act1_alpha;
    ops::packed_weight act1_beta;
    ops::packed_weight conv1_w;
    ops::packed_weight conv1_b;
    ops::packed_weight act2_alpha;
    ops::packed_weight act2_beta;
    ops::packed_weight conv2_w;
    ops::packed_weight conv2_b;
};

/** One transposed convolution block of the DAC decoder. */
struct dac_block {
    ops::packed_weight act_alpha;
    ops::packed_weight act_beta;
    ops::packed_weight conv_w;
    ops::packed_weight conv_b;
    residual_unit res[3];
};

struct upsample {
    ops::packed_weight conv_w;
    ops::packed_weight conv_b;
    conv_next_block convnext;
};

struct decoder {
    ops::packed_weight quant_first_codebook;
    ops::packed_weight quant_first_out_proj;
    ops::packed_weight quant_rest_codebook;
    ops::packed_weight quant_rest_out_proj;
    ops::packed_weight pre_conv_w;
    ops::packed_weight pre_conv_b;
    ops::packed_weight transformer_in_proj_w;
    ops::packed_weight transformer_in_proj_b;
    transformer_layer transformer_layers[8];
    ops::packed_weight transformer_output_norm_w;
    ops::packed_weight transformer_out_proj_w;
    ops::packed_weight transformer_out_proj_b;
    upsample up[2];
    ops::packed_weight dac_entry_w;
    ops::packed_weight dac_entry_b;
    dac_block dac[4];
    ops::packed_weight post_snake_alpha;
    ops::packed_weight post_snake_beta;
    ops::packed_weight post_conv_w;
    ops::packed_weight post_conv_b;
    int transformer_n_layer;
    int transformer_n_embd;
    int transformer_n_head;
    int transformer_n_head_kv;
    int transformer_head_dim;
    int transformer_ffn;
    int transformer_swa;
    float transformer_eps;
    float transformer_rope_base;
    int up_n_block;
    int dac_n_block;
    int dac_n_res;
    int dac_out_channels[4];
    int dac_strides[4];
    int dac_kernels[4];
    int dac_in_channels;
};

/** Persistent state of the waveform decoder across window flushes. */
struct persistence {
    float transformer_pos;
    std::unique_ptr<float[]> transformer_k[8];
    std::unique_ptr<float[]> transformer_v[8];
    std::unique_ptr<float[]> pre_conv;
    std::unique_ptr<float[]> up_dwconv[2];
    std::unique_ptr<float[]> dac_entry;
    std::unique_ptr<float[]> dac_tail[4];
    std::unique_ptr<float[]> dac_res[4][3];
    std::unique_ptr<float[]> post_conv;
};

struct speaker_encoder_block {
    ops::packed_weight conv_pw1_w;
    ops::packed_weight conv_pw1_b;
    ops::packed_weight res2_w[7];
    ops::packed_weight res2_b[7];
    ops::packed_weight conv_pw2_w;
    ops::packed_weight conv_pw2_b;
    ops::packed_weight se_conv1_w;
    ops::packed_weight se_conv1_b;
    ops::packed_weight se_conv2_w;
    ops::packed_weight se_conv2_b;
};

struct speaker_encoder {
    ops::packed_weight conv1_w;
    ops::packed_weight conv1_b;
    speaker_encoder_block blocks[3];
    ops::packed_weight conv_out_w;
    ops::packed_weight conv_out_b;
    ops::packed_weight asp_tdnn_w;
    ops::packed_weight asp_tdnn_b;
    ops::packed_weight asp_attn_w;
    ops::packed_weight asp_attn_b;
    ops::packed_weight fc_w;
    ops::packed_weight fc_b;
};

/** Special token ids read from the backbone vocabulary. */
struct token_map {
    std::int32_t codec_0;
    std::int32_t codec_bos;
    std::int32_t codec_eos;
    std::int32_t codec_pad;
    std::int32_t codec_think;
    std::int32_t codec_think_bos;
    std::int32_t codec_think_eos;
    std::int32_t tts_pad;
    std::int32_t tts_bos;
    std::int32_t tts_eos;
    std::int32_t lang_chinese;
    std::int32_t lang_english;
    std::int32_t lang_french;
    std::int32_t lang_german;
    std::int32_t lang_italian;
    std::int32_t lang_japanese;
    std::int32_t lang_korean;
    std::int32_t lang_portuguese;
    std::int32_t lang_russian;
    std::int32_t lang_spanish;
};

} // namespace manotete::inference::tts
