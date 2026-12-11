#include <array>
#include <cstddef>
#include <cstdint>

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
    float *final_normed = static_cast<float *>(state.arena.alloc(
        static_cast<std::size_t>(state.n_embd) * sizeof(float)));

    ops::rms_norm(ops::rms_norm_inputs{.x = x + (rows - 1) * state.n_embd,
                                       .weight = state.output_norm.get()},

                  ops::norm_shape{.rows = 1,
                                  .dim = static_cast<int>(state.n_embd),
                                  .eps = state.rms_eps},

                  final_normed);

    const ops::packed_weight &output_weights =
        state.output.data != nullptr ? state.output : state.token_embd;

    if (ops::linear(final_normed, output_weights.data, output_weights.type, 1,
                    static_cast<int>(state.n_embd),
                    static_cast<int>(state.vocab_size), state.logits.get(),
                    state.arena) != 0) {
        return -1;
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
    const std::uint32_t rows = static_cast<std::uint32_t>(seq);
    const std::uint32_t kv_dim = state.n_kv_head * state.head_dim;

    auto *x = static_cast<float *>(memory.alloc(static_cast<std::size_t>(rows) *
                                                state.n_embd * sizeof(float)));

    auto *normed = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_embd * sizeof(float)));

    auto *q_raw = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_head *
                     state.head_dim * sizeof(float)));

    auto *q = static_cast<float *>(memory.alloc(static_cast<std::size_t>(rows) *
                                                state.n_head * state.head_dim *
                                                sizeof(float)));

    auto *qn = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_head *
                     state.head_dim * sizeof(float)));

    auto *k_raw = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_kv_head *
                     state.head_dim * sizeof(float)));

    auto *k = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_kv_head *
                     state.head_dim * sizeof(float)));

    auto *kn = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_kv_head *
                     state.head_dim * sizeof(float)));

    auto *v_raw = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_kv_head *
                     state.head_dim * sizeof(float)));

    auto *v = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_kv_head *
                     state.head_dim * sizeof(float)));

    auto *attended = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * state.n_head *
                     state.head_dim * sizeof(float)));

    auto *merged = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_embd * sizeof(float)));

    auto *gate = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_ff * sizeof(float)));

    auto *up = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_ff * sizeof(float)));

    auto *hidden = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_ff * sizeof(float)));

    auto *delta = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(rows) * state.n_embd * sizeof(float)));

    std::array<std::int32_t, batch_tokens> positions{};

    for (std::size_t t = 0; t < seq; ++t) {
        positions[t] = static_cast<std::int32_t>(state.n_past + t);
    }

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
        for (std::size_t t = 0; t < seq; ++t) {
            if (ops::weight_dequant_rows(
                    state.token_embd.data, state.token_embd.type, state.n_embd,
                    ops::row_window{.row_begin = tokens[t], .row_count = 1},

                    x + t * state.n_embd) != 0) {
                return -3;
            }
        }
    }

    for (std::uint32_t l = 0; l < state.n_layer; ++l) {
        if (state.gpu.device != nullptr && l < state.gpu.layer_count) {
            if (translate::layer(state.gpu, view, pass, l, rows, x) != 0) {
                return -4;
            }

            continue;
        }

        if (state.gpu.device != nullptr) {
            const int sync =
                translate::sync_host(state.gpu, view, pass, rows, x);

            if (sync != 0) {
                return sync;
            }
        }

        const model::transformer_block &layer = state.layers[l];

        ops::rms_norm(ops::rms_norm_inputs{.x = x,
                                           .weight = static_cast<const float *>(
                                               layer.attn_norm.data)},

                      ops::norm_shape{.rows = static_cast<int>(rows),
                                      .dim = static_cast<int>(state.n_embd),
                                      .eps = state.rms_eps},

                      normed);

        if (ops::linear(normed, layer.attn_q.data, layer.attn_q.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(state.n_head * state.head_dim), q_raw,
                        memory) != 0 ||
            ops::linear(normed, layer.attn_k.data, layer.attn_k.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(kv_dim), k_raw, memory) != 0 ||
            ops::linear(normed, layer.attn_v.data, layer.attn_v.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(kv_dim), v_raw, memory) != 0) {
            return -4;
        }

        ops::split_heads(
            q_raw,

            ops::head_layout{.seq = static_cast<int>(rows),
                             .n_head = static_cast<int>(state.n_head),
                             .head_dim = static_cast<int>(state.head_dim)},

            q);

        ops::split_heads(
            k_raw,

            ops::head_layout{.seq = static_cast<int>(rows),
                             .n_head = static_cast<int>(state.n_kv_head),
                             .head_dim = static_cast<int>(state.head_dim)},

            k);

        ops::split_heads(
            v_raw,

            ops::head_layout{.seq = static_cast<int>(rows),
                             .n_head = static_cast<int>(state.n_kv_head),
                             .head_dim = static_cast<int>(state.head_dim)},

            v);

        if (ops::rope_1d(q, positions.data(), static_cast<int>(state.n_head),
                         static_cast<int>(rows),
                         static_cast<int>(state.head_dim), state.rope_freq_base,
                         memory) != 0 ||
            ops::rope_1d(k, positions.data(), static_cast<int>(state.n_kv_head),
                         static_cast<int>(rows),
                         static_cast<int>(state.head_dim), state.rope_freq_base,
                         memory) != 0) {
            return -5;
        }

        ops::rms_norm(
            ops::rms_norm_inputs{.x = q, .weight = layer.attn_q_norm.get()},

            ops::norm_shape{.rows = static_cast<int>(rows * state.n_head),
                            .dim = static_cast<int>(state.head_dim),
                            .eps = state.rms_eps},

            qn);

        ops::rms_norm(
            ops::rms_norm_inputs{.x = k, .weight = layer.attn_k_norm.get()},

            ops::norm_shape{.rows = static_cast<int>(rows * state.n_kv_head),
                            .dim = static_cast<int>(state.head_dim),
                            .eps = state.rms_eps},

            kn);

        if (state.caches[l].append(kn, v, static_cast<int>(rows)) != 0) {
            return -2;
        }

        if (ops::attention_kv(state.caches[l], qn,
                              static_cast<int>(state.n_head),
                              static_cast<int>(rows), attended, memory) != 0) {
            return -4;
        }

        ops::merge_heads(
            attended,

            ops::head_layout{.seq = static_cast<int>(rows),
                             .n_head = static_cast<int>(state.n_head),
                             .head_dim = static_cast<int>(state.head_dim)},

            merged);

        if (ops::linear(merged, layer.attn_output.data, layer.attn_output.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(state.n_embd), delta, memory) != 0) {
            return -4;
        }

        ops::add(x, delta, static_cast<int>(rows * state.n_embd), x);

        ops::rms_norm(ops::rms_norm_inputs{.x = x,
                                           .weight = static_cast<const float *>(
                                               layer.ffn_norm.data)},

                      ops::norm_shape{.rows = static_cast<int>(rows),
                                      .dim = static_cast<int>(state.n_embd),
                                      .eps = state.rms_eps},

                      normed);

        if (ops::linear(normed, layer.ffn_gate.data, layer.ffn_gate.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(state.n_ff), gate, memory) != 0 ||
            ops::linear(normed, layer.ffn_up.data, layer.ffn_up.type,
                        static_cast<int>(rows), static_cast<int>(state.n_embd),
                        static_cast<int>(state.n_ff), up, memory) != 0) {
            return -4;
        }

        ops::swiglu(ops::swiglu_inputs{.gate = gate, .up = up},
                    static_cast<int>(rows * state.n_ff), hidden);

        if (ops::linear(hidden, layer.ffn_down.data, layer.ffn_down.type,
                        static_cast<int>(rows), static_cast<int>(state.n_ff),
                        static_cast<int>(state.n_embd), delta, memory) != 0) {
            return -4;
        }

        ops::add(x, delta, static_cast<int>(rows * state.n_embd), x);
    }

    if (state.gpu.device != nullptr) {
        const int end_state = translate::end(state.gpu, view, pass, rows, x);

        if (end_state < 0) {
            return end_state;
        }

        if (end_state == 0) {
            state.n_past += seq;
            return 0;
        }
    }

    const int final_result = final_cpu(state, x, rows);

    if (final_result != 0) {
        return final_result;
    }

    state.n_past += seq;
    return 0;
}
} // namespace manotete::inference::translate
