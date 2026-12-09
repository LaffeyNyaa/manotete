#include "manotete/inference/translate/gpu_pipeline.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "manotete/inference/cancel.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/ops/weights.h"

namespace manotete::inference::translate {

using model::transformer_block;
using ops::weight_bytes;
using ops::weight_row_bytes;

namespace {

constexpr int ok = 0;
constexpr int fallback = 1;
constexpr int error = -1;

std::uint32_t groups(std::uint32_t count) { return (count + 63u) / 64u; }

std::size_t kv_cache_bytes(const model_view &model) {
    return static_cast<std::size_t>(model.n_kv_head) * model.head_dim *
           model.context_size * sizeof(float);
}

gpu::buffer_id push_buffer(gpu::device &device, const void *data,
                           std::size_t bytes, gpu::buffer_kind kind) {
    const gpu::buffer_id id =
        device.create_buffer(bytes, kind, gpu::buffer_owner::Translation);

    try {
        device.buffer_upload(id, data, bytes, 0);
    } catch (...) {
        device.destroy_buffer(id);
        throw;
    }

    return id;
}

void upload_block(gpu_state &state, const model_view &model,
                  std::uint32_t index) {
    gpu::device &device = *state.device;
    const transformer_block &layer = model.layers[index];
    layer_state &gpu_layer = state.layers[index];
    const std::uint32_t in_dim = model.n_embd;
    const std::uint32_t q_rows = model.n_head * model.head_dim;
    const std::uint32_t kv_rows = model.n_kv_head * model.head_dim;

    const std::uint32_t kv_bytes =
        static_cast<std::uint32_t>(kv_cache_bytes(model));

    if (layer.attn_norm.type != ops::weight_type::F32 ||
        layer.ffn_norm.type != ops::weight_type::F32) {
        throw std::runtime_error("unsupported layer norm weight format");
    }

    gpu_layer.attn_norm = push_buffer(device, layer.attn_norm.data,
                                      static_cast<std::size_t>(in_dim) * 4u,
                                      gpu::buffer_kind::Storage);

    gpu_layer.attn_q_norm =
        push_buffer(device, layer.attn_q_norm,
                    static_cast<std::size_t>(model.head_dim) * 4u,
                    gpu::buffer_kind::Storage);

    gpu_layer.attn_k_norm =
        push_buffer(device, layer.attn_k_norm,
                    static_cast<std::size_t>(model.head_dim) * 4u,
                    gpu::buffer_kind::Storage);

    gpu_layer.ffn_norm = push_buffer(device, layer.ffn_norm.data,
                                     static_cast<std::size_t>(in_dim) * 4u,
                                     gpu::buffer_kind::Storage);

    gpu_layer.attn_q = push_buffer(device, layer.attn_q.data,
                                   weight_bytes(layer.attn_q, in_dim, q_rows),
                                   gpu::buffer_kind::Weight);

    gpu_layer.attn_k = push_buffer(device, layer.attn_k.data,
                                   weight_bytes(layer.attn_k, in_dim, kv_rows),
                                   gpu::buffer_kind::Weight);

    gpu_layer.attn_v = push_buffer(device, layer.attn_v.data,
                                   weight_bytes(layer.attn_v, in_dim, kv_rows),
                                   gpu::buffer_kind::Weight);

    gpu_layer.attn_output =
        push_buffer(device, layer.attn_output.data,
                    weight_bytes(layer.attn_output, in_dim, in_dim),
                    gpu::buffer_kind::Weight);

    gpu_layer.ffn_gate =
        push_buffer(device, layer.ffn_gate.data,
                    weight_bytes(layer.ffn_gate, in_dim, model.n_ff),
                    gpu::buffer_kind::Weight);

    gpu_layer.ffn_up =
        push_buffer(device, layer.ffn_up.data,
                    weight_bytes(layer.ffn_up, in_dim, model.n_ff),
                    gpu::buffer_kind::Weight);

    gpu_layer.ffn_down =
        push_buffer(device, layer.ffn_down.data,
                    weight_bytes(layer.ffn_down, model.n_ff, in_dim),
                    gpu::buffer_kind::Weight);

    gpu_layer.cache = device.create_buffer(kv_bytes, gpu::buffer_kind::Storage,
                                           gpu::buffer_owner::Translation);

    gpu_layer.v_cache = device.create_buffer(
        kv_bytes, gpu::buffer_kind::Storage, gpu::buffer_owner::Translation);

    gpu_layer.attn_q_type = layer.attn_q.type;
    gpu_layer.attn_k_type = layer.attn_k.type;
    gpu_layer.attn_v_type = layer.attn_v.type;
    gpu_layer.attn_output_type = layer.attn_output.type;
    gpu_layer.ffn_gate_type = layer.ffn_gate.type;
    gpu_layer.ffn_up_type = layer.ffn_up.type;
    gpu_layer.ffn_down_type = layer.ffn_down.type;
}

void norm(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weight,
          gpu::buffer_id out, std::uint32_t rows, std::uint32_t dim, float eps,
          std::uint32_t src_off) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    params.eps = eps;
    params.aux0 = src_off;
    const gpu::binding bindings[] = {{1, x}, {2, weight}, {5, out}};
    device.dispatch("rms_norm", rows, 1u, 1u, params, bindings);
}

void matmul(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type type, std::uint32_t rows, std::uint32_t in_dim,
            std::uint32_t out_dim, gpu::buffer_id out) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = in_dim;
    params.out = out_dim;
    params.flags = static_cast<std::uint32_t>(type);
    params.aux2 = ops::matmul_wave_rows(type, out_dim);
    params.aux3 = ops::matmul_seq_tile(type, out_dim, rows);
    const gpu::binding bindings[] = {{1, x}, {2, weights}, {5, out}};

    device.dispatch("matmul", ops::matmul_groups(type, out_dim),
                    ops::matmul_seq_groups(type, out_dim, rows), 1u, params,
                    bindings);
}

void split_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t rows, std::uint32_t head_dim,
                 std::uint32_t heads) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = head_dim;
    params.out = heads;
    const gpu::binding bindings[] = {{1, src}, {5, dst}};

    device.dispatch("split_heads", groups(heads * rows * head_dim), 1u, 1u,
                    params, bindings);
}

void merge_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t rows, std::uint32_t head_dim,
                 std::uint32_t heads) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = head_dim;
    params.out = heads;
    const gpu::binding bindings[] = {{1, src}, {5, dst}};

    device.dispatch("merge_heads", groups(heads * rows * head_dim), 1u, 1u,
                    params, bindings);
}

void rope(gpu::device &device, gpu::buffer_id x, gpu::buffer_id positions,
          std::uint32_t rows, std::uint32_t head_dim, std::uint32_t heads,
          float theta_scale) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = head_dim;
    params.out = heads;
    params.scale = theta_scale;
    const gpu::binding bindings[] = {{1, x}, {2, positions}};

    device.dispatch("rope_1d", groups(head_dim / 2u), rows, heads, params,
                    bindings);
}

void add(gpu::device &device, gpu::buffer_id a, gpu::buffer_id b,
         gpu::buffer_id out, std::uint32_t count) {
    gpu::param_block params{};
    params.rows = count;
    const gpu::binding bindings[] = {{1, a}, {2, b}, {5, out}};
    device.dispatch("add", groups(count), 1u, 1u, params, bindings);
}

void swiglu(gpu::device &device, gpu::buffer_id gate, gpu::buffer_id up,
            gpu::buffer_id out, std::uint32_t count) {
    gpu::param_block params{};
    params.rows = count;
    const gpu::binding bindings[] = {{1, gate}, {2, up}, {5, out}};
    device.dispatch("swiglu", groups(count), 1u, 1u, params, bindings);
}

gpu::buffer_id x_slot(gpu::device &device, pass_state &pass, std::uint32_t slot,
                      std::uint32_t rows, std::uint32_t n_embd) {
    if (pass.x[slot] == 0) {
        pass.x[slot] = device.arena_alloc(static_cast<std::size_t>(rows) *
                                              n_embd * sizeof(float),
                                          gpu::buffer_owner::Translation);
    }

    return pass.x[slot];
}

} // namespace

std::size_t gpu_fixed_bytes(const model_view &model) {
    const std::uint32_t in_dim = model.n_embd;

    std::size_t bytes =
        weight_bytes(model.token_embd, in_dim, model.vocab_size);

    if (model.output.data != nullptr) {
        bytes += weight_bytes(model.output, in_dim, model.vocab_size);
    }

    bytes += static_cast<std::size_t>(in_dim) * 4u;

    bytes += kv_cache_bytes(model) * 2u * model.n_layer;

    return bytes;
}

std::size_t gpu_plan_layers(const model_view &model, std::size_t budget_bytes,
                            std::size_t *out_bytes) {
    if (out_bytes != nullptr) {
        *out_bytes = 0;
    }

    const std::uint32_t in_dim = model.n_embd;
    const std::uint32_t q_rows = model.n_head * model.head_dim;
    const std::uint32_t kv_rows = model.n_kv_head * model.head_dim;
    std::size_t total = 0;
    std::size_t planned = 0;

    for (std::uint32_t i = 0; i < model.n_layer; ++i) {
        const transformer_block &layer = model.layers[i];
        std::size_t bytes = 0;
        bytes += weight_row_bytes(layer.attn_norm.type, in_dim);
        bytes += weight_row_bytes(layer.ffn_norm.type, in_dim);
        bytes += static_cast<std::size_t>(model.head_dim) * 4u * 2u;
        bytes += weight_bytes(layer.attn_q, in_dim, q_rows);
        bytes += weight_bytes(layer.attn_k, in_dim, kv_rows);
        bytes += weight_bytes(layer.attn_v, in_dim, kv_rows);
        bytes += weight_bytes(layer.attn_output, in_dim, in_dim);
        bytes += weight_bytes(layer.ffn_gate, in_dim, model.n_ff);
        bytes += weight_bytes(layer.ffn_up, in_dim, model.n_ff);
        bytes += weight_bytes(layer.ffn_down, model.n_ff, in_dim);

        if (total + bytes > budget_bytes) {
            break;
        }

        total += bytes;
        ++planned;
    }

    if (out_bytes != nullptr) {
        *out_bytes = total;
    }

    return planned;
}

void gpu_detach(gpu_state &state) {
    if (state.device != nullptr) {
        state.device->destroy_owned(gpu::buffer_owner::Translation);
    }

    state = gpu_state{};
}

std::uint32_t gpu_attach(gpu_state &state, gpu::device &device,
                         const model_view &model,
                         std::uint32_t requested_layers) {
    gpu_detach(state);

    try {
        state.device = &device;

        const std::uint32_t resident_layers =
            requested_layers < model.n_layer ? requested_layers : model.n_layer;

        state.layers.assign(resident_layers != 0
                                ? static_cast<std::size_t>(resident_layers)
                                : 1u,
                            layer_state{});

        state.token_embd = push_buffer(
            device, model.token_embd.data,
            weight_bytes(model.token_embd, model.n_embd, model.vocab_size),
            gpu::buffer_kind::Weight);

        if (model.output.data != nullptr) {
            state.output = push_buffer(
                device, model.output.data,
                weight_bytes(model.output, model.n_embd, model.vocab_size),
                gpu::buffer_kind::Weight);
        } else {
            state.output = state.token_embd;
        }

        if (model.output_norm != nullptr) {
            state.output_norm =
                push_buffer(device, model.output_norm,
                            static_cast<std::size_t>(model.n_embd) * 4u,
                            gpu::buffer_kind::Storage);
        }

        for (std::uint32_t i = 0; i < resident_layers; ++i) {
            upload_block(state, model, i);
            manotete::inference::check_cancelled();
        }

        if (!device.prewarm()) {
            gpu_detach(state);
            return 0;
        }

        state.layer_count = resident_layers;
        return resident_layers;
    } catch (const manotete::inference::cancelled_error &) {
        gpu_detach(state);
        throw;
    } catch (...) {
        gpu_detach(state);
        return 0;
    }
}

int begin(gpu_state &state, const model_view &model, pass_state &pass,
          std::uint32_t rows, const std::uint32_t *tokens, std::size_t n_past) {
    if (state.device == nullptr || state.token_embd == 0) {
        return fallback;
    }

    try {
        gpu::device &device = *state.device;
        device.arena_reset(gpu::buffer_owner::Translation);
        pass = pass_state{};

        const std::size_t ids_bytes =
            static_cast<std::size_t>(rows) * sizeof(std::uint32_t);

        std::vector<std::int32_t> positions(rows);

        for (std::uint32_t t = 0; t < rows; ++t) {
            positions[t] = static_cast<std::int32_t>(n_past + t);
        }

        pass.positions =
            device.arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

        device.buffer_upload(pass.positions, positions.data(), ids_bytes, 0);

        const gpu::buffer_id tokens_buf =
            device.arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

        device.buffer_upload(tokens_buf, tokens, ids_bytes, 0);

        pass.x[0] = device.arena_alloc(static_cast<std::size_t>(rows) *
                                           model.n_embd * sizeof(float),
                                       gpu::buffer_owner::Translation);

        gpu::param_block params{};
        params.rows = rows;
        params.dim = model.n_embd;
        params.flags = static_cast<std::uint32_t>(model.token_embd.type);

        const gpu::binding bindings[] = {
            {1, state.token_embd}, {2, tokens_buf}, {5, pass.x[0]}};

        device.dispatch("gather", groups(model.n_embd), rows, 1u, params,
                        bindings);

        pass.x_on_gpu = true;
        return ok;
    } catch (...) {
        return error;
    }
}

int sync_host(gpu_state &state, const model_view &model, pass_state &pass,
              std::uint32_t rows, float *x) {
    if (!pass.x_on_gpu) {
        return ok;
    }

    try {
        gpu::device &device = *state.device;

        const std::size_t bytes =
            static_cast<std::size_t>(rows) * model.n_embd * sizeof(float);

        device.buffer_download(pass.x[pass.x_current], x, bytes, 0);
    } catch (...) {
        return error;
    }

    pass.x_on_gpu = false;
    return ok;
}

int layer(gpu_state &state, const model_view &model, pass_state &pass,
          std::uint32_t index, std::uint32_t rows, float *x) {
    if (state.device == nullptr) {
        return error;
    }

    try {
        gpu::device &device = *state.device;
        const std::uint32_t n_embd = model.n_embd;
        const std::uint32_t head_dim = model.head_dim;
        const std::uint32_t n_head = model.n_head;
        const std::uint32_t n_kv_head = model.n_kv_head;
        const std::uint32_t hidden = n_head * head_dim;
        const std::uint32_t kv_dim = n_kv_head * head_dim;
        const std::uint32_t n_ff = model.n_ff;
        const std::uint32_t max_seq = model.context_size;
        const std::uint32_t seq = rows;

        const std::size_t x_bytes =
            static_cast<std::size_t>(rows) * n_embd * sizeof(float);

        const layer_state &gpu_layer = state.layers[index];

        if (!pass.x_on_gpu) {
            if (pass.x[0] == 0) {
                pass.x[0] =
                    device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);
            }

            device.buffer_upload(pass.x[0], x, x_bytes, 0);
            pass.x_on_gpu = true;
        }

        const gpu::buffer_id normed =
            device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

        norm(device, pass.x[pass.x_current], gpu_layer.attn_norm, normed, seq,
             n_embd, model.rms_eps, 0u);

        const gpu::buffer_id q_raw = device.arena_alloc(
            static_cast<std::size_t>(rows) * hidden * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id raw = device.arena_alloc(
            static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id v_raw = device.arena_alloc(
            static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
            gpu::buffer_owner::Translation);

        matmul(device, normed, gpu_layer.attn_q, gpu_layer.attn_q_type, seq,
               n_embd, hidden, q_raw);

        matmul(device, normed, gpu_layer.attn_k, gpu_layer.attn_k_type, seq,
               n_embd, kv_dim, raw);

        matmul(device, normed, gpu_layer.attn_v, gpu_layer.attn_v_type, seq,
               n_embd, kv_dim, v_raw);

        const gpu::buffer_id q = device.arena_alloc(
            static_cast<std::size_t>(rows) * hidden * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id qn = device.arena_alloc(
            static_cast<std::size_t>(rows) * hidden * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id k = device.arena_alloc(
            static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id kn = device.arena_alloc(
            static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id v = device.arena_alloc(
            static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
            gpu::buffer_owner::Translation);

        split_heads(device, q_raw, q, seq, head_dim, n_head);
        split_heads(device, raw, k, seq, head_dim, n_kv_head);
        split_heads(device, v_raw, v, seq, head_dim, n_kv_head);

        const float theta_scale = std::pow(
            model.rope_freq_base, -2.0f / static_cast<float>(head_dim));

        rope(device, q, pass.positions, seq, head_dim, n_head, theta_scale);
        rope(device, k, pass.positions, seq, head_dim, n_kv_head, theta_scale);

        norm(device, q, gpu_layer.attn_q_norm, qn, seq * n_head, head_dim,
             model.rms_eps, 0u);

        norm(device, k, gpu_layer.attn_k_norm, kn, seq * n_kv_head, head_dim,
             model.rms_eps, 0u);

        ops::kv_cache &cache = model.caches[index];
        const std::uint32_t n_kv = static_cast<std::uint32_t>(cache.n_kv());

        {
            gpu::param_block params{};
            params.rows = seq;
            params.dim = head_dim;
            params.out = n_kv_head;
            params.aux0 = n_kv;
            params.aux1 = max_seq;

            const gpu::binding bindings[] = {
                {1, kn}, {2, v}, {5, gpu_layer.cache}, {6, gpu_layer.v_cache}};

            device.dispatch("kv_append", groups(head_dim), seq, n_kv_head,
                            params, bindings);
        }

        cache.set_n_kv(cache.n_kv() + static_cast<std::int32_t>(seq));

        const gpu::buffer_id attended = device.arena_alloc(
            static_cast<std::size_t>(rows) * hidden * sizeof(float),
            gpu::buffer_owner::Translation);

        const gpu::buffer_id scores = device.arena_alloc(
            static_cast<std::size_t>(n_head) * seq * max_seq * sizeof(float),
            gpu::buffer_owner::Translation);

        {
            gpu::param_block params{};
            params.rows = seq;
            params.dim = head_dim;
            params.out = n_head;
            params.aux0 = static_cast<std::uint32_t>(cache.n_kv());
            params.aux1 = max_seq;
            params.aux2 = n_kv_head;
            params.scale = 1.0f / std::sqrt(static_cast<float>(head_dim));

            const gpu::binding bindings[] = {{1, qn},
                                             {2, gpu_layer.cache},
                                             {3, gpu_layer.v_cache},
                                             {5, attended},
                                             {7, scores}};

            device.dispatch("attention_kv", n_head, seq, 1u, params, bindings);
        }

        const gpu::buffer_id merged =
            device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

        merge_heads(device, attended, merged, seq, head_dim, n_head);

        const gpu::buffer_id attn_delta =
            device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

        matmul(device, merged, gpu_layer.attn_output,
               gpu_layer.attn_output_type, seq, n_embd, n_embd, attn_delta);

        {
            const std::uint32_t next = 1u - pass.x_current;

            const gpu::buffer_id x_next =
                x_slot(device, pass, next, rows, n_embd);

            add(device, pass.x[pass.x_current], attn_delta, x_next,
                rows * n_embd);

            pass.x_current = next;
        }

        const gpu::buffer_id normed_ffn =
            device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

        norm(device, pass.x[pass.x_current], gpu_layer.ffn_norm, normed_ffn,
             seq, n_embd, model.rms_eps, 0u);

        const std::size_t ffn_bytes =
            static_cast<std::size_t>(rows) * n_ff * sizeof(float);

        const gpu::buffer_id gate =
            device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

        const gpu::buffer_id up =
            device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

        const gpu::buffer_id hidden_buf =
            device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

        const gpu::buffer_id ffn_delta =
            device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

        matmul(device, normed_ffn, gpu_layer.ffn_gate, gpu_layer.ffn_gate_type,
               seq, n_embd, n_ff, gate);

        matmul(device, normed_ffn, gpu_layer.ffn_up, gpu_layer.ffn_up_type, seq,
               n_embd, n_ff, up);

        swiglu(device, gate, up, hidden_buf, rows * n_ff);

        matmul(device, hidden_buf, gpu_layer.ffn_down, gpu_layer.ffn_down_type,
               seq, n_ff, n_embd, ffn_delta);

        {
            const std::uint32_t next = 1u - pass.x_current;

            const gpu::buffer_id x_next =
                x_slot(device, pass, next, rows, n_embd);

            add(device, pass.x[pass.x_current], ffn_delta, x_next,
                rows * n_embd);

            pass.x_current = next;
        }

        return ok;
    } catch (...) {
        return error;
    }
}

int end(gpu_state &state, const model_view &model, pass_state &pass,
        std::uint32_t rows, float *x) {
    if (state.device == nullptr) {
        return error;
    }

    try {
        gpu::device &device = *state.device;
        const std::uint32_t n_embd = model.n_embd;
        const std::uint32_t last_row = rows - 1u;

        if (state.output == 0 || state.output_norm == 0) {
            const int sync = sync_host(state, model, pass, rows, x);
            return sync != 0 ? sync : fallback;
        }

        std::uint32_t src_off;

        if (!pass.x_on_gpu) {
            const std::size_t row_bytes =
                static_cast<std::size_t>(n_embd) * sizeof(float);

            if (pass.x[0] == 0) {
                pass.x[0] = device.arena_alloc(row_bytes,
                                               gpu::buffer_owner::Translation);

                src_off = 0u;
            } else {
                src_off = last_row * n_embd;
            }

            device.buffer_upload(
                pass.x[0], x + static_cast<std::size_t>(last_row) * n_embd,
                row_bytes, static_cast<std::size_t>(src_off) * sizeof(float));

            pass.x_current = 0u;
            pass.x_on_gpu = true;
        } else {
            src_off = last_row * n_embd;
        }

        const gpu::buffer_id normed =
            device.arena_alloc(static_cast<std::size_t>(n_embd) * sizeof(float),
                               gpu::buffer_owner::Translation);

        norm(device, pass.x[pass.x_current], state.output_norm, normed, 1u,
             n_embd, model.rms_eps, src_off);

        const gpu::buffer_id logits = device.arena_alloc(
            static_cast<std::size_t>(model.vocab_size) * sizeof(float),
            gpu::buffer_owner::Translation);

        matmul(device, normed, state.output, model.token_embd.type, 1u, n_embd,
               model.vocab_size, logits);

        device.buffer_download(
            logits, model.logits,
            static_cast<std::size_t>(model.vocab_size) * sizeof(float), 0);

        return ok;
    } catch (...) {
        return error;
    }
}

} // namespace manotete::inference::translate
