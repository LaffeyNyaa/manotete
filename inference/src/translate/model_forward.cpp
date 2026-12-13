#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>

#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/ops/rope.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_state.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_pipeline.h"
#include "manotete/inference/translate/model_state.h"

namespace manotete::inference::translate {
namespace {
int final_cpu(model_state &state, const float *x, std::size_t rows) {
    auto *final_normed = static_cast<float *>(state.arena.alloc(
        static_cast<std::size_t>(state.n_embd) * sizeof(float)));

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = std::next(
                x, static_cast<std::ptrdiff_t>(
                       (rows - 1) * static_cast<std::size_t>(state.n_embd))),
            .weight = state.output_norm.data(),
        },
        ops::norm_shape{
            .rows = 1,
            .dim = static_cast<int>(state.n_embd),
            .eps = state.rms_eps,
        },
        final_normed);

    const ops::packed_weight &output_weights =
        state.output.data != nullptr ? state.output : state.token_embd;

    if (ops::linear(final_normed, output_weights.data, output_weights.type, 1,
                    static_cast<int>(state.n_embd),
                    static_cast<int>(state.vocab_size), state.logits.data(),
                    state.arena) != 0) {
        return -1;
    }

    return 0;
}

/** Rows a forward pass needs, all carved from the model arena at once. */
struct forward_scratch {
    float *x;
    float *normed;
    float *q_raw;
    float *q;
    float *qn;
    float *k_raw;
    float *k;
    float *kn;
    float *v_raw;
    float *v;
    float *attended;
    float *merged;
    float *gate;
    float *up;
    float *hidden;
    float *delta;
};

float *alloc_rows(ops::arena &memory, std::uint32_t rows, std::uint32_t width) {
    return static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * width * sizeof(float)));
}

forward_scratch alloc_scratch(ops::arena &memory, std::uint32_t rows,
                              const model_state &state) {
    const std::uint32_t q_width = state.n_head * state.head_dim;
    const std::uint32_t kv_width = state.n_kv_head * state.head_dim;

    return forward_scratch{
        .x = alloc_rows(memory, rows, state.n_embd),
        .normed = alloc_rows(memory, rows, state.n_embd),
        .q_raw = alloc_rows(memory, rows, q_width),
        .q = alloc_rows(memory, rows, q_width),
        .qn = alloc_rows(memory, rows, q_width),
        .k_raw = alloc_rows(memory, rows, kv_width),
        .k = alloc_rows(memory, rows, kv_width),
        .kn = alloc_rows(memory, rows, kv_width),
        .v_raw = alloc_rows(memory, rows, kv_width),
        .v = alloc_rows(memory, rows, kv_width),
        .attended = alloc_rows(memory, rows, q_width),
        .merged = alloc_rows(memory, rows, state.n_embd),
        .gate = alloc_rows(memory, rows, state.n_ff),
        .up = alloc_rows(memory, rows, state.n_ff),
        .hidden = alloc_rows(memory, rows, state.n_ff),
        .delta = alloc_rows(memory, rows, state.n_embd),
    };
}

/** Block inputs that stay the same while every layer runs. */
struct block_inputs {
    const forward_scratch *scratch;
    const std::array<std::int32_t, batch_tokens> *positions;
    std::uint32_t rows;
    std::uint32_t kv_dim;
};

/** One decoder block on the CPU, including its two residual additions. */
int forward_block_cpu(model_state &state, const block_inputs &in,
                      std::uint32_t l) {
    ops::arena &memory = state.arena;
    const forward_scratch &scratch = *in.scratch;
    const std::uint32_t rows = in.rows;
    const model::transformer_block &layer = state.layers.at(l);

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.x,
            .weight = static_cast<const float *>(layer.attn_norm.data),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows),
            .dim = static_cast<int>(state.n_embd),
            .eps = state.rms_eps,
        },
        scratch.normed);

    if (ops::linear(scratch.normed, layer.attn_q.data, layer.attn_q.type,
                    static_cast<int>(rows), static_cast<int>(state.n_embd),
                    static_cast<int>(state.n_head * state.head_dim),
                    scratch.q_raw, memory) != 0 ||
        ops::linear(scratch.normed, layer.attn_k.data, layer.attn_k.type,
                    static_cast<int>(rows), static_cast<int>(state.n_embd),
                    static_cast<int>(in.kv_dim), scratch.k_raw, memory) != 0 ||
        ops::linear(scratch.normed, layer.attn_v.data, layer.attn_v.type,
                    static_cast<int>(rows), static_cast<int>(state.n_embd),
                    static_cast<int>(in.kv_dim), scratch.v_raw, memory) != 0) {
        return -4;
    }

    ops::split_heads(scratch.q_raw,
                     ops::head_layout{
                         .seq = static_cast<int>(rows),
                         .n_head = static_cast<int>(state.n_head),
                         .head_dim = static_cast<int>(state.head_dim),
                     },
                     scratch.q);

    ops::split_heads(scratch.k_raw,
                     ops::head_layout{
                         .seq = static_cast<int>(rows),
                         .n_head = static_cast<int>(state.n_kv_head),
                         .head_dim = static_cast<int>(state.head_dim),
                     },
                     scratch.k);

    ops::split_heads(scratch.v_raw,
                     ops::head_layout{
                         .seq = static_cast<int>(rows),
                         .n_head = static_cast<int>(state.n_kv_head),
                         .head_dim = static_cast<int>(state.head_dim),
                     },
                     scratch.v);

    if (ops::rope_1d(scratch.q, in.positions->data(),
                     static_cast<int>(state.n_head), static_cast<int>(rows),
                     static_cast<int>(state.head_dim), state.rope_freq_base,
                     memory) != 0 ||
        ops::rope_1d(scratch.k, in.positions->data(),
                     static_cast<int>(state.n_kv_head), static_cast<int>(rows),
                     static_cast<int>(state.head_dim), state.rope_freq_base,
                     memory) != 0) {
        return -5;
    }

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.q,
            .weight = layer.attn_q_norm.data(),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows * state.n_head),
            .dim = static_cast<int>(state.head_dim),
            .eps = state.rms_eps,
        },
        scratch.qn);

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.k,
            .weight = layer.attn_k_norm.data(),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows * state.n_kv_head),
            .dim = static_cast<int>(state.head_dim),
            .eps = state.rms_eps,
        },
        scratch.kn);

    if (state.caches.at(l).append(scratch.kn, scratch.v,
                                  static_cast<int>(rows)) != 0) {
        return -2;
    }

    if (ops::attention_kv(
            state.caches.at(l), scratch.qn, static_cast<int>(state.n_head),
            static_cast<int>(rows), scratch.attended, memory) != 0) {
        return -4;
    }

    ops::merge_heads(scratch.attended,
                     ops::head_layout{
                         .seq = static_cast<int>(rows),
                         .n_head = static_cast<int>(state.n_head),
                         .head_dim = static_cast<int>(state.head_dim),
                     },
                     scratch.merged);

    if (ops::linear(
            scratch.merged, layer.attn_output.data, layer.attn_output.type,
            static_cast<int>(rows), static_cast<int>(state.n_embd),
            static_cast<int>(state.n_embd), scratch.delta, memory) != 0) {
        return -4;
    }

    ops::add(ops::pair_inputs{.a = scratch.x, .b = scratch.delta},
             static_cast<int>(rows * state.n_embd), scratch.x);

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.x,
            .weight = static_cast<const float *>(layer.ffn_norm.data),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows),
            .dim = static_cast<int>(state.n_embd),
            .eps = state.rms_eps,
        },
        scratch.normed);

    if (ops::linear(scratch.normed, layer.ffn_gate.data, layer.ffn_gate.type,
                    static_cast<int>(rows), static_cast<int>(state.n_embd),
                    static_cast<int>(state.n_ff), scratch.gate, memory) != 0 ||
        ops::linear(scratch.normed, layer.ffn_up.data, layer.ffn_up.type,
                    static_cast<int>(rows), static_cast<int>(state.n_embd),
                    static_cast<int>(state.n_ff), scratch.up, memory) != 0) {
        return -4;
    }

    ops::swiglu(ops::swiglu_inputs{.gate = scratch.gate, .up = scratch.up},
                static_cast<int>(rows * state.n_ff), scratch.hidden);

    if (ops::linear(scratch.hidden, layer.ffn_down.data, layer.ffn_down.type,
                    static_cast<int>(rows), static_cast<int>(state.n_ff),
                    static_cast<int>(state.n_embd), scratch.delta,
                    memory) != 0) {
        return -4;
    }

    ops::add(ops::pair_inputs{.a = scratch.x, .b = scratch.delta},
             static_cast<int>(rows * state.n_embd), scratch.x);

    return 0;
}

/** Runs every block, keeping the resident prefix on the device. */
int forward_layers(model_state &state, const model_view &view, pass_state &pass,
                   const block_inputs &in) {
    for (std::uint32_t l = 0; l < state.n_layer; ++l) {
        if (state.gpu.device != nullptr && l < state.gpu.layer_count) {
            if (translate::layer(state.gpu, view, pass, l, in.rows,
                                 in.scratch->x) != 0) {
                return -4;
            }

            continue;
        }

        if (state.gpu.device != nullptr) {
            const int sync = translate::sync_host(state.gpu, view, pass,
                                                  in.rows, in.scratch->x);

            if (sync != 0) {
                return sync;
            }
        }

        const int block = forward_block_cpu(state, in, l);

        if (block != 0) {
            return block;
        }
    }

    return 0;
}

/** Gathers token embeddings on the CPU for the layers that are not resident. */
int embed_tokens(model_state &state, const forward_scratch &scratch,
                 const std::uint32_t *tokens, std::size_t seq) {
    const std::span<const std::uint32_t> token_cells{tokens, seq};

    const std::span<float> x_cells{
        scratch.x,
        seq * static_cast<std::size_t>(state.n_embd),
    };

    for (std::size_t t = 0; t != seq; ++t) {
        if (ops::weight_dequant_rows(
                state.token_embd.data, state.token_embd.type, state.n_embd,
                ops::row_window{
                    .row_begin = token_cells.subspan(t, 1).front(),
                    .row_count = 1,
                },
                x_cells
                    .subspan(t * static_cast<std::size_t>(state.n_embd),
                             static_cast<std::size_t>(state.n_embd))
                    .data()) != 0) {
            return -3;
        }
    }

    return 0;
}
} // namespace

int model_forward(model_state &state, const std::uint32_t *tokens,
                  std::size_t seq) {
    if (tokens == nullptr || seq == 0) {
        return -1;
    }

    if (state.n_past + seq > state.context_size || seq > state.batch_size) {
        return -2;
    }

    ops::arena &memory = state.arena;
    memory.reset();

    const model_view view = model_device_view(state);
    const auto rows = static_cast<std::uint32_t>(seq);
    forward_scratch scratch = alloc_scratch(memory, rows, state);

    std::array<std::int32_t, batch_tokens> positions{};

    for (std::size_t t = 0; t < seq; ++t) {
        positions.at(t) = static_cast<std::int32_t>(state.n_past + t);
    }

    const block_inputs in{
        .scratch = &scratch,
        .positions = &positions,
        .rows = rows,
        .kv_dim = state.n_kv_head * state.head_dim,
    };

    pass_state pass{};
    int gather_state = 1;

    if (state.gpu.device != nullptr) {
        gather_state =
            translate::begin(state.gpu, view, pass, rows, tokens, state.n_past);

        if (gather_state < 0) {
            return gather_state;
        }
    }

    if (gather_state == 1) {
        const int embedded = embed_tokens(state, scratch, tokens, seq);

        if (embedded != 0) {
            return embedded;
        }
    }

    const int advanced = forward_layers(state, view, pass, in);

    if (advanced != 0) {
        return advanced;
    }

    if (state.gpu.device != nullptr) {
        const int end_state =
            translate::end(state.gpu, view, pass, rows, scratch.x);

        if (end_state < 0) {
            return end_state;
        }

        if (end_state == 0) {
            state.n_past += seq;
            return 0;
        }
    }

    const int final_result = final_cpu(state, scratch.x, rows);

    if (final_result != 0) {
        return final_result;
    }

    state.n_past += seq;
    return 0;
}
} // namespace manotete::inference::translate
