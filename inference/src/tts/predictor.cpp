#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
using model::transformer_block;

namespace {
std::uint32_t predictor_next_random(std::uint32_t &state) {
    std::uint32_t x = state;
    x ^= x >> 12u;
    x ^= x << 25u;
    x ^= x >> 27u;
    state = x;
    return x * 0x2545F491U;
}

/** Vocabulary width and beam cap of one sampler pass. */
struct sample_shape {
    int n_vocab;
    int top_k;
};

std::int32_t predictor_sample(const float *logits, sample_shape shape,
                              std::uint32_t &rng_state) {
    const int n_vocab = shape.n_vocab;
    int top_k = shape.top_k;

    std::array<int, static_cast<std::size_t>(codebooks) * 32> indices{};
    std::array<float, static_cast<std::size_t>(codebooks) * 32> values{};

    if (top_k > codebooks * 32) {
        top_k = codebooks * 32;
    }

    int found = 0;

    for (int j = 0; j < n_vocab; ++j) {
        const float v = logits[j];

        if (!(v > -INFINITY) || (found == top_k && !(v > values[top_k - 1]))) {
            continue;
        }

        int at = found < top_k ? found : top_k - 1;

        while (at > 0 && values[at - 1] < v) {
            values[at] = values[at - 1];
            indices[at] = indices[at - 1];
            --at;
        }

        values[at] = v;
        indices[at] = j;

        if (found < top_k) {
            ++found;
        }
    }

    for (int i = found; i < top_k; ++i) {
        indices[i] = -1;
        values[i] = -INFINITY;
    }

    float max_value = -INFINITY;

    for (int i = 0; i < top_k; ++i) {
        if (values[i] > max_value) {
            max_value = values[i];
        }
    }

    float total = 0.0F;

    for (int i = 0; i < top_k; ++i) {
        values[i] = std::exp(values[i] - max_value);
        total += values[i];
    }

    float cumulative = 0.0F;

    const float draw =
        static_cast<float>(predictor_next_random(rng_state) & 0xFFFFFFU) /
        static_cast<float>(0x1000000U);

    for (int i = 0; i < top_k; ++i) {
        cumulative += values[i] / total;

        if (cumulative >= draw) {
            return indices[i];
        }
    }

    return indices[top_k - 1];
}

/** Where one layer runs: its row position and its index in the model. */
struct layer_step {
    int position;
    int layer_id;
};

int predictor_layer_forward(predictor &pred, ops::arena &memory,
                            const transformer_block &layer, float *x,
                            layer_step step, float *out) {
    const int position = step.position;
    const int layer_id = step.layer_id;
    const int n_embd = pred.n_embd;
    const int n_head = pred.n_head;
    const int n_head_kv = pred.n_head_kv;
    const int head_dim = pred.head_dim;
    const std::int32_t positions[1] = {position};

    auto *h = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_embd) * sizeof(float)));

    auto *q = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_head) *
                     static_cast<std::size_t>(head_dim) * sizeof(float)));

    auto *k = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_head_kv) *
                     static_cast<std::size_t>(head_dim) * sizeof(float)));

    auto *v = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_head_kv) *
                     static_cast<std::size_t>(head_dim) * sizeof(float)));

    auto *attn = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_head) *
                     static_cast<std::size_t>(head_dim) * sizeof(float)));

    auto *merged = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_head) *
                     static_cast<std::size_t>(head_dim) * sizeof(float)));

    auto *proj = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_embd) * sizeof(float)));

    auto *gate = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(pred.n_ff) * sizeof(float)));

    auto *up = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(pred.n_ff) * sizeof(float)));

    auto *ffn = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(pred.n_ff) * sizeof(float)));

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = x, .weight = static_cast<const float *>(layer.attn_norm.data)},

        ops::norm_shape{.rows = 1, .dim = n_embd, .eps = pred.eps}, h);

    if (ops::linear(h, layer.attn_q.data, layer.attn_q.type, 1, n_embd,
                    n_head * head_dim, q, memory) != 0) {
        return -1;
    }

    ops::rms_norm(
        ops::rms_norm_inputs{.x = q, .weight = layer.attn_q_norm.get()},

        ops::norm_shape{.rows = n_head, .dim = head_dim, .eps = pred.eps}, q);

    if (ops::rope_1d(q, positions, n_head, 1, head_dim, pred.rope_base,
                     memory) != 0) {
        return -1;
    }

    if (ops::linear(h, layer.attn_k.data, layer.attn_k.type, 1, n_embd,
                    n_head_kv * head_dim, k, memory) != 0) {
        return -1;
    }

    ops::rms_norm(
        ops::rms_norm_inputs{.x = k, .weight = layer.attn_k_norm.get()},

        ops::norm_shape{.rows = n_head_kv, .dim = head_dim, .eps = pred.eps},
        k);

    if (ops::rope_1d(k, positions, n_head_kv, 1, head_dim, pred.rope_base,
                     memory) != 0) {
        return -1;
    }

    if (ops::linear(h, layer.attn_v.data, layer.attn_v.type, 1, n_embd,
                    n_head_kv * head_dim, v, memory) != 0) {
        return -1;
    }

    if (pred.kv[layer_id].append(k, v, 1) != 0) {
        return -1;
    }

    if (ops::attention_kv_fa(pred.kv[layer_id], q, n_head, 1, attn, memory) !=
        0) {
        return -1;
    }

    ops::merge_heads(
        attn,
        ops::head_layout{.seq = 1, .n_head = n_head, .head_dim = head_dim},

        merged);

    if (ops::linear(merged, layer.attn_output.data, layer.attn_output.type, 1,
                    n_head * head_dim, n_embd, proj, memory) != 0) {
        return -1;
    }

    ops::add(x, proj, n_embd, x);

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = x, .weight = static_cast<const float *>(layer.ffn_norm.data)},

        ops::norm_shape{.rows = 1, .dim = n_embd, .eps = pred.eps}, h);

    if (ops::linear(h, layer.ffn_gate.data, layer.ffn_gate.type, 1, n_embd,
                    pred.n_ff, gate, memory) != 0) {
        return -1;
    }

    if (ops::linear(h, layer.ffn_up.data, layer.ffn_up.type, 1, n_embd,
                    pred.n_ff, up, memory) != 0) {
        return -1;
    }

    ops::swiglu(ops::swiglu_inputs{.gate = gate, .up = up}, pred.n_ff, ffn);

    if (ops::linear(ffn, layer.ffn_down.data, layer.ffn_down.type, 1, pred.n_ff,
                    n_embd, proj, memory) != 0) {
        return -1;
    }

    ops::add(x, proj, n_embd, out);
    return 0;
}

int predictor_forward_steps(predictor &pred, runtime &execution, float *x,
                            int start_position, float *out) {
    if (execution.gpu != nullptr) {
        return gpu_predictor_row(pred, *execution.gpu, x, start_position, out);
    }

    ops::arena &memory = *execution.scratch;

    for (int l = 0; l < pred.n_layer; ++l) {
        memory.reset();

        if (predictor_layer_forward(pred, memory, pred.layers[l], x,
                                    {.position = start_position, .layer_id = l},

                                    out) != 0) {
            return -1;
        }

        if (l + 1 < pred.n_layer) {
            std::memcpy(x, out,
                        static_cast<std::size_t>(pred.n_embd) * sizeof(float));
        }
    }

    memory.reset();
    return 0;
}

void head_cpu(predictor &pred, ops::arena &memory, const float *state,
              int step_index, float *logits) {
    const void *weights =
        static_cast<const char *>(pred.head.data) +
        weight_row_offset(
            pred.head.type,
            ops::weight_row_span{
                .row_elems = static_cast<std::uint64_t>(pred.n_code_vocab) *
                             static_cast<std::uint64_t>(pred.n_embd),
                .row_offset = static_cast<std::uint64_t>(step_index)});

    ops::linear(state, weights, pred.head.type, 1, pred.n_embd,
                pred.n_code_vocab, logits, memory);
}

/** Row position in the kv stream and acoustic step index of one code pass. */
struct codes_step {
    int position;
    int step_index;
};

int predictor_codes(predictor &pred, runtime &execution, ops::arena &memory,
                    float *x, codes_step cursor, float *logits, float *state) {
    const int position = cursor.position;
    const int step_index = cursor.step_index;

    if (execution.gpu != nullptr) {
        if (gpu_predictor_row(pred, *execution.gpu, x, position, nullptr) !=
            0) {
            return -1;
        }

        return gpu_predictor_head(pred, *execution.gpu, step_index, logits);
    }

    if (predictor_forward_steps(pred, execution, x, position, state) != 0) {
        return -1;
    }

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = state,
            .weight = static_cast<const float *>(pred.code_norm.data)},

        ops::norm_shape{.rows = 1, .dim = pred.n_embd, .eps = pred.eps}, state);

    head_cpu(pred, memory, state, step_index, logits);
    return 0;
}

int predictor_project_in(predictor &pred, ops::arena &memory, float *x) {
    if (pred.proj_in_w.data == nullptr) {
        return 0;
    }

    const int n_embd = pred.n_embd;

    auto *out = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_embd) * sizeof(float)));

    if (ops::linear(x, pred.proj_in_w.data, pred.proj_in_w.type, 1, n_embd,
                    n_embd, out, memory) != 0) {
        return -1;
    }

    if (pred.proj_in_b.data != nullptr) {
        ops::add(out, static_cast<const float *>(pred.proj_in_b.data), n_embd,
                 out);
    }

    std::memcpy(x, out, static_cast<std::size_t>(n_embd) * sizeof(float));
    memory.reset();
    return 0;
}
} // namespace

void predictor_reset(predictor &pred, runtime &execution) {
    if (execution.gpu != nullptr) {
        gpu_predictor_reset(*execution.gpu);
    }

    for (int l = 0; l < pred.n_layer; ++l) {
        pred.kv[l].set_n_kv(0);
    }

    execution.scratch->reset();
}

int predictor_step(predictor &pred, runtime &execution, const float *h_state,
                   predictor_seed start, std::int32_t *codes, float *feedback) {
    const int code0 = start.code0;
    const std::uint32_t seed = start.seed;
    const int n_embd = pred.n_embd;
    ops::arena &memory = *execution.scratch;
    predictor_reset(pred, execution);

    host_pool &pool = *execution.host;

    fit(pool.x, static_cast<std::size_t>(n_embd));
    fit(pool.out, static_cast<std::size_t>(n_embd));
    fit(pool.code_vocab, static_cast<std::size_t>(pred.n_code_vocab));
    fit(pool.code0, static_cast<std::size_t>(n_embd));

    float *x = pool.x.data();
    float *out = pool.out.data();
    float *logits = pool.code_vocab.data();
    float *code0_embd = pool.code0.data();

    std::uint32_t rng_state = seed | 1U;
    codes[0] = code0;

    weight_row(pred.out_embd, static_cast<std::uint64_t>(n_embd),
               static_cast<std::uint64_t>(code0), code0_embd);

    std::memcpy(x, h_state, static_cast<std::size_t>(n_embd) * sizeof(float));

    if (predictor_project_in(pred, memory, x) != 0 ||
        predictor_forward_steps(pred, execution, x, 0,
                                execution.gpu != nullptr ? nullptr : out) !=
            0) {
        return -1;
    }

    std::memcpy(x, code0_embd,
                static_cast<std::size_t>(n_embd) * sizeof(float));

    if (predictor_project_in(pred, memory, x) != 0 ||
        predictor_codes(pred, execution, memory, x,
                        {.position = 1, .step_index = 0}, logits, out) != 0) {
        return -1;
    }

    codes[1] = predictor_sample(
        logits, {.n_vocab = pred.n_code_vocab, .top_k = 50}, rng_state);

    for (int step = 1; step < n_acoustic; ++step) {
        weight_row(pred.embd, static_cast<std::uint64_t>(n_embd),
                   static_cast<std::uint64_t>(step - 1) *
                           static_cast<std::uint64_t>(pred.n_code_vocab) +
                       static_cast<std::uint64_t>(codes[step]),
                   x);

        if (predictor_project_in(pred, memory, x) != 0 ||
            predictor_codes(pred, execution, memory, x,
                            {.position = step + 1, .step_index = step}, logits,

                            out) != 0) {
            return -1;
        }

        codes[step + 1] = predictor_sample(
            logits, {.n_vocab = pred.n_code_vocab, .top_k = 50}, rng_state);
    }

    std::memcpy(feedback, code0_embd,
                static_cast<std::size_t>(n_embd) * sizeof(float));

    for (int step = 1; step <= n_acoustic; ++step) {
        weight_row(pred.embd, static_cast<std::uint64_t>(n_embd),
                   static_cast<std::uint64_t>(step - 1) *
                           static_cast<std::uint64_t>(pred.n_code_vocab) +
                       static_cast<std::uint64_t>(codes[step]),
                   out);

        ops::add(feedback, out, n_embd, feedback);
    }

    memory.reset();
    return 0;
}
} // namespace manotete::inference::tts
