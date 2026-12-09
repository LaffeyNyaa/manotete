#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <new>
#include <optional>
#include <stdexcept>

#include "manotete/inference/cancel.h"
#include "manotete/inference/log.h"
#include "manotete/inference/tts/model_loading.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {

using model::transformer_block;
using ops::packed_weight;

namespace {

constexpr int layer_cancel_stride = 2;

void load_i32(model::gguf &ctx, const char *key, int &out, int fallback) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);
    out = value ? static_cast<int>(*value) : fallback;
}

constexpr std::size_t block_weight_count = 9;

const char *const backbone_parts[] = {
    "blk.%d.attn_norm.weight",   "blk.%d.attn_q.weight",
    "blk.%d.attn_k.weight",      "blk.%d.attn_v.weight",
    "blk.%d.attn_output.weight", "blk.%d.ffn_norm.weight",
    "blk.%d.ffn_gate.weight",    "blk.%d.ffn_up.weight",
    "blk.%d.ffn_down.weight",
};

static_assert(sizeof(backbone_parts) / sizeof(backbone_parts[0]) ==
                  block_weight_count,
              "backbone block parts and weights must match");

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

        block_load(ctx, backbone_parts, "blk.%d.attn_q_norm.weight",
                   "blk.%d.attn_k_norm.weight", bb.layers[i], i);

        if (bb.kv[i].init(bb.n_head_kv, kv_capacity, bb.head_dim) != 0) {
            throw std::bad_alloc();
        }
    }
}

} // namespace

void block_load(model::gguf &ctx, const char *const *parts,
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

void backbone_load(backbone &bb, sampling_config &sampling, const char *path) {
    log_record(manotete_log_level::Info, manotete_log_stage::BackboneParsing,
               path);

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

    log_record(manotete_log_level::Info,
               manotete_log_stage::BackboneLayersLoaded, bb.n_layer);

    delete bb.gguf;
    bb.gguf = nullptr;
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

} // namespace manotete::inference::tts
