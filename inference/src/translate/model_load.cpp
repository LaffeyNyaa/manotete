#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/translate/model_state.h"

namespace manotete::inference::translate {
namespace {
struct weight_entry {
    std::string_view suffix;
    ops::packed_weight *weight;
};

std::uint32_t read_u32(model::gguf &ctx, std::string_view key) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);

    if (!value) {
        throw std::runtime_error(std::string("missing metadata key ") +
                                 std::string(key));
    }

    return *value;
}

std::uint32_t read_u32_or(model::gguf &ctx, std::string_view key,
                          std::uint32_t fallback) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);
    return value ? *value : fallback;
}
} // namespace

void model_release(model_state &state) {
    translate::gpu_detach(state.gpu);
    model::weight_destroy(state.token_embd);
    model::weight_destroy(state.output);
    state.output_norm = {};

    if (!state.layers.empty()) {
        for (std::uint32_t i = 0; i < state.n_layer; ++i) {
            model::transformer_block &layer = state.layers.at(i);
            model::weight_destroy(layer.attn_norm);
            model::weight_destroy(layer.attn_q);
            model::weight_destroy(layer.attn_k);
            model::weight_destroy(layer.attn_v);
            model::weight_destroy(layer.attn_output);
            model::weight_destroy(layer.ffn_norm);
            model::weight_destroy(layer.ffn_gate);
            model::weight_destroy(layer.ffn_up);
            model::weight_destroy(layer.ffn_down);
        }

        state.layers = std::vector<model::transformer_block>();
    }

    if (!state.caches.empty()) {
        for (std::uint32_t i = 0; i < state.n_layer; ++i) {
            state.caches.at(i).destroy();
        }

        state.caches = std::vector<ops::kv_cache>();
    }

    state.arena_buffer = {};
    state.logits = {};
}

void model_load(model_state &state, std::string_view path) {
    const std::size_t arena_bytes =
        static_cast<std::size_t>(48U) * 1024U * 1024U;

    try {
        model::gguf ctx(path);

        const std::optional<std::string_view> architecture =
            ctx.get_string("general.architecture");

        if (!architecture || *architecture != "hunyuan-dense") {
            throw std::runtime_error("unsupported model architecture");
        }

        state.n_layer = read_u32(ctx, "hunyuan-dense.block_count");
        state.n_embd = read_u32(ctx, "hunyuan-dense.embedding_length");
        state.n_head = read_u32(ctx, "hunyuan-dense.attention.head_count");

        state.n_kv_head = read_u32_or(
            ctx, "hunyuan-dense.attention.head_count_kv", state.n_head);

        if (state.n_layer == 0 || state.n_embd == 0 || state.n_head == 0 ||
            state.n_kv_head == 0 || state.n_head % state.n_kv_head != 0) {
            throw std::runtime_error("invalid model attention dimensions");
        }

        state.head_dim = read_u32_or(
            ctx, "hunyuan-dense.attention.key_length",
            state.n_embd % state.n_head == 0 ? state.n_embd / state.n_head : 0);

        if (state.head_dim == 0) {
            throw std::runtime_error("invalid model attention dimensions");
        }

        state.rope_freq_base = 10000.0F;

        if (const std::optional<double> freq_base =
                ctx.get_f64("hunyuan-dense.rope.freq_base")) {
            state.rope_freq_base = static_cast<float>(*freq_base);
        } else if (const std::optional<float> freq_base_32 =
                       ctx.get_f32("hunyuan-dense.rope.freq_base")) {
            state.rope_freq_base = *freq_base_32;
        }

        const std::optional<std::uint64_t> token_embd_index =
            ctx.find_tensor("token_embd.weight");

        if (!token_embd_index) {
            throw std::runtime_error("missing token_embd.weight");
        }

        const model::gguf_tensor &token_embd_tensor =
            ctx.tensor(*token_embd_index);

        if (token_embd_tensor.dim_count < 2) {
            throw std::runtime_error("token_embd.weight needs two dimensions");
        }

        state.vocab_size =
            static_cast<std::uint32_t>(token_embd_tensor.dims.at(1));

        state.context_size = context_tokens;
        state.batch_size = batch_tokens;
        state.sampling_top_k = 20;
        state.sampling_top_p = 0.8F;
        state.sampling_temp = 0.7F;

        if (const std::optional<std::uint32_t> top_k =
                ctx.get_u32("general.sampling.top_k")) {
            state.sampling_top_k = static_cast<std::int32_t>(*top_k);
        }

        if (const std::optional<float> top_p =
                ctx.get_f32("general.sampling.top_p")) {
            state.sampling_top_p = *top_p;
        }

        if (const std::optional<float> temp =
                ctx.get_f32("general.sampling.temp")) {
            state.sampling_temp = *temp;
        }

        model::weight_load(ctx, "token_embd.weight", state.token_embd);
        state.output_norm = model::float_load(ctx, "output_norm.weight");

        if (ctx.find_tensor("output.weight")) {
            model::weight_load(ctx, "output.weight", state.output);
        }

        state.layers.resize(static_cast<std::size_t>(state.n_layer));

        state.caches.resize(static_cast<std::size_t>(state.n_layer));

        for (std::uint32_t i = 0; i < state.n_layer; ++i) {
            if (state.caches.at(i).init(static_cast<int>(state.n_kv_head),
                                        static_cast<int>(state.context_size),
                                        static_cast<int>(state.head_dim)) !=
                0) {
                throw std::invalid_argument("invalid kv cache dimensions");
            }
        }

        for (std::uint32_t i = 0; i < state.n_layer; ++i) {
            model::transformer_block &layer = state.layers.at(i);

            const auto entries = std::to_array<weight_entry>({
                {
                    .suffix = "attn_norm.weight",
                    .weight = &layer.attn_norm,
                },
                {.suffix = "attn_q.weight", .weight = &layer.attn_q},
                {.suffix = "attn_k.weight", .weight = &layer.attn_k},
                {.suffix = "attn_v.weight", .weight = &layer.attn_v},
                {
                    .suffix = "attn_output.weight",
                    .weight = &layer.attn_output,
                },
                {.suffix = "ffn_norm.weight", .weight = &layer.ffn_norm},
                {.suffix = "ffn_gate.weight", .weight = &layer.ffn_gate},
                {.suffix = "ffn_up.weight", .weight = &layer.ffn_up},
                {.suffix = "ffn_down.weight", .weight = &layer.ffn_down},
            });

            for (const weight_entry &entry : entries) {
                const std::string name =
                    std::format("blk.{}.{}", i, entry.suffix);

                model::weight_load(ctx, name, *entry.weight);
            }

            const std::string q_norm_name =
                std::format("blk.{}.attn_q_norm.weight", i);

            const std::string k_norm_name =
                std::format("blk.{}.attn_k_norm.weight", i);

            layer.attn_q_norm = model::float_load(ctx, q_norm_name);

            layer.attn_k_norm = model::float_load(ctx, k_norm_name);
        }

        const std::optional<std::uint64_t> ffn_index =
            ctx.find_tensor("blk.0.ffn_up.weight");

        if (!ffn_index) {
            throw std::runtime_error("missing blk.0.ffn_up.weight");
        }

        state.n_ff =
            static_cast<std::uint32_t>(ctx.tensor(*ffn_index).dims.at(1));

        state.arena_buffer.resize(arena_bytes);

        state.logits.resize(static_cast<std::size_t>(state.vocab_size));

        state.arena =
            ops::arena(std::as_writable_bytes(std::span{state.arena_buffer}));
    } catch (...) {
        model_release(state);
        throw;
    }
}
} // namespace manotete::inference::translate
