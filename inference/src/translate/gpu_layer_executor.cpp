#include "manotete/inference/translate/gpu_layer_executor.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <stdexcept>
#include <vector>

#include "manotete/inference/log_sink.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/session.h"

namespace manotete::inference::translate {
gpu_layer_executor::gpu_layer_executor(gpu::device &device,
                                       const model_view &model,
                                       pass_state &pass)
    : device_(&device), model_(&model), pass_(&pass) {}

gpu::buffer_id gpu_layer_executor::alloc_rows(std::uint32_t rows,
                                              std::uint32_t dim) {
    return device_->arena_alloc(static_cast<std::size_t>(rows) * dim *
                                    sizeof(float),
                                gpu::buffer_owner::Translation);
}

gpu::buffer_id gpu_layer_executor::x_slot(std::uint32_t slot,
                                          std::uint32_t rows,
                                          std::uint32_t n_embd) {
    if (pass_->x.at(slot) == 0) {
        pass_->x.at(slot) = alloc_rows(rows, n_embd);
    }

    return pass_->x.at(slot);
}

void gpu_layer_executor::gather(const gather_buffers &buffers,
                                std::uint32_t rows) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = model_->n_embd;
    params.flags = static_cast<std::uint32_t>(model_->token_embd->type());

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = buffers.token_embd},
        gpu::binding{.slot = 2, .buffer = buffers.tokens},
        gpu::binding{.slot = 5, .buffer = buffers.out},
    });

    device_->dispatch("gather", groups(model_->n_embd), rows, 1U, params,
                      bindings);
}

void gpu_layer_executor::norm(gpu::buffer_id x, gpu::buffer_id weight,
                              gpu::buffer_id out, const norm_launch &shape) {
    gpu::param_block params{};
    params.rows = shape.rows;
    params.dim = shape.dim;
    params.eps = shape.eps;
    params.aux0 = shape.src_off;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = weight},
        gpu::binding{.slot = 5, .buffer = out},
    });

    device_->dispatch("rms_norm", shape.rows, 1U, 1U, params, bindings);
}

void gpu_layer_executor::matmul(gpu::buffer_id x, gpu::buffer_id weights,
                                ops::weight_type type,
                                const matmul_shape &shape,
                                gpu::buffer_id result) {
    gpu::param_block params{};
    params.rows = shape.rows;
    params.dim = shape.in_dim;
    params.out = shape.out_dim;
    params.flags = static_cast<std::uint32_t>(type);
    params.aux2 = ops::matmul_wave_rows(type, shape.out_dim);
    params.aux3 = ops::matmul_seq_tile(type, shape.out_dim, shape.rows);

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = weights},
        gpu::binding{.slot = 5, .buffer = result},
    });

    device_->dispatch("matmul", ops::matmul_groups(type, shape.out_dim),
                      ops::matmul_seq_groups(type, shape.out_dim, shape.rows),
                      1U, params, bindings);
}

void gpu_layer_executor::split_heads(gpu::buffer_id src, gpu::buffer_id dst,
                                     const head_geometry &geometry) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = src},
        gpu::binding{.slot = 5, .buffer = dst},
    });

    device_->dispatch(
        "split_heads",
        groups(geometry.heads * geometry.rows * geometry.head_dim), 1U, 1U,
        params, bindings);
}

void gpu_layer_executor::merge_heads(gpu::buffer_id src, gpu::buffer_id dst,
                                     const head_geometry &geometry) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = src},
        gpu::binding{.slot = 5, .buffer = dst},
    });

    device_->dispatch(
        "merge_heads",
        groups(geometry.heads * geometry.rows * geometry.head_dim), 1U, 1U,
        params, bindings);
}

void gpu_layer_executor::rope(gpu::buffer_id x, const head_geometry &geometry,
                              float theta_scale) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;
    params.scale = theta_scale;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = pass_->positions},
    });

    device_->dispatch("rope_1d", groups(geometry.head_dim / 2U), geometry.rows,
                      geometry.heads, params, bindings);
}

void gpu_layer_executor::add(gpu::buffer_id a, gpu::buffer_id b,
                             const elementwise_write &target) {
    gpu::param_block params{};
    params.rows = target.count;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = a},
        gpu::binding{.slot = 2, .buffer = b},
        gpu::binding{.slot = 5, .buffer = target.out},
    });

    device_->dispatch("add", groups(target.count), 1U, 1U, params, bindings);
}

void gpu_layer_executor::swiglu(gpu::buffer_id gate, gpu::buffer_id up,
                                const elementwise_write &target) {
    gpu::param_block params{};
    params.rows = target.count;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = gate},
        gpu::binding{.slot = 2, .buffer = up},
        gpu::binding{.slot = 5, .buffer = target.out},
    });

    device_->dispatch("swiglu", groups(target.count), 1U, 1U, params, bindings);
}

void gpu_layer_executor::commit_residual(std::uint32_t rows,
                                         std::uint32_t n_embd,
                                         gpu::buffer_id delta) {
    const std::uint32_t next = 1U - pass_->x_current;
    const gpu::buffer_id x_next = x_slot(next, rows, n_embd);

    add(pass_->x.at(pass_->x_current), delta,
        elementwise_write{.out = x_next, .count = rows * n_embd});

    pass_->x_current = next;
}

void gpu_layer_executor::prepare_input(gpu::buffer_id token_embd,
                                       std::uint32_t rows,
                                       const std::uint32_t *tokens,
                                       std::size_t n_past) {
    const std::size_t ids_bytes =
        static_cast<std::size_t>(rows) * sizeof(std::uint32_t);

    std::vector<std::int32_t> positions(rows);

    for (std::uint32_t t = 0; t < rows; ++t) {
        positions.at(t) = static_cast<std::int32_t>(n_past + t);
    }

    pass_->positions =
        device_->arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

    device_->buffer_upload(pass_->positions,
                           std::as_bytes(std::span{positions}), 0);

    const gpu::buffer_id tokens_buf =
        device_->arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

    device_->buffer_upload(tokens_buf, std::as_bytes(std::span{tokens, rows}),
                           0);

    pass_->x.at(0) = alloc_rows(rows, model_->n_embd);

    gather(
        {.token_embd = token_embd, .tokens = tokens_buf, .out = pass_->x.at(0)},
        rows);

    pass_->x_on_gpu = true;
}

void gpu_layer_executor::upload_carried(std::uint32_t rows, float *x) {
    if (pass_->x_on_gpu) {
        return;
    }

    if (pass_->x.at(0) == 0) {
        pass_->x.at(0) = alloc_rows(rows, model_->n_embd);
    }

    device_->buffer_upload(
        pass_->x.at(0),
        std::as_writable_bytes(
            std::span{x, static_cast<std::size_t>(rows) * model_->n_embd}),
        0);

    pass_->x_on_gpu = true;
}

void gpu_layer_executor::output_stage(const output_buffers &buffers,
                                      std::uint32_t rows, float *x) {
    const std::uint32_t n_embd = model_->n_embd;
    const std::uint32_t last_row = rows - 1U;
    std::uint32_t src_off = 0U;

    if (!pass_->x_on_gpu) {
        if (pass_->x.at(0) == 0) {
            pass_->x.at(0) = alloc_rows(1U, n_embd);
            src_off = 0U;
        } else {
            src_off = last_row * n_embd;
        }

        device_->buffer_upload(
            pass_->x.at(0),
            std::as_writable_bytes(std::span{
                std::next(x, static_cast<std::ptrdiff_t>(
                                 static_cast<std::size_t>(last_row) * n_embd)),
                static_cast<std::size_t>(n_embd)}),
            static_cast<std::size_t>(src_off) * sizeof(float));

        pass_->x_current = 0U;
        pass_->x_on_gpu = true;
    } else {
        src_off = last_row * n_embd;
    }

    const gpu::buffer_id normed = alloc_rows(1U, n_embd);

    norm(pass_->x.at(pass_->x_current), buffers.norm, normed,
         norm_launch{
             .rows = 1U,
             .dim = n_embd,
             .eps = model_->rms_eps,
             .src_off = src_off,
         });

    const gpu::buffer_id logits = alloc_rows(1U, model_->vocab_size);

    matmul(normed, buffers.projection, model_->token_embd->type(),
           matmul_shape{
               .rows = 1U,
               .in_dim = n_embd,
               .out_dim = model_->vocab_size,
           },
           logits);

    device_->buffer_download(
        logits,
        std::as_writable_bytes(std::span{model_->logits, model_->vocab_size}),
        0);
}

attention_projection
gpu_layer_executor::attention_project(const layer_state &gpu_layer,
                                      std::uint32_t rows) {
    const std::uint32_t n_embd = model_->n_embd;
    const std::uint32_t head_dim = model_->head_dim;
    const std::uint32_t n_head = model_->n_head;
    const std::uint32_t n_kv_head = model_->n_kv_head;
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_dim = n_kv_head * head_dim;
    const std::uint32_t seq = rows;

    const gpu::buffer_id normed = alloc_rows(rows, n_embd);

    norm(pass_->x.at(pass_->x_current), gpu_layer.attn_norm, normed,
         norm_launch{
             .rows = seq,
             .dim = n_embd,
             .eps = model_->rms_eps,
             .src_off = 0U,
         });

    const gpu::buffer_id q_raw = alloc_rows(rows, hidden);
    const gpu::buffer_id raw = alloc_rows(rows, kv_dim);
    const gpu::buffer_id v_raw = alloc_rows(rows, kv_dim);

    matmul(normed, gpu_layer.attn_q, gpu_layer.attn_q_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = hidden},
           q_raw);

    matmul(normed, gpu_layer.attn_k, gpu_layer.attn_k_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = kv_dim}, raw);

    matmul(normed, gpu_layer.attn_v, gpu_layer.attn_v_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = kv_dim},
           v_raw);

    const gpu::buffer_id q = alloc_rows(rows, hidden);
    const gpu::buffer_id qn = alloc_rows(rows, hidden);
    const gpu::buffer_id k = alloc_rows(rows, kv_dim);
    const gpu::buffer_id kn = alloc_rows(rows, kv_dim);
    const gpu::buffer_id v = alloc_rows(rows, kv_dim);

    const head_geometry q_geometry{
        .rows = seq,
        .head_dim = head_dim,
        .heads = n_head,
    };

    const head_geometry kv_geometry{
        .rows = seq,
        .head_dim = head_dim,
        .heads = n_kv_head,
    };

    split_heads(q_raw, q, q_geometry);
    split_heads(raw, k, kv_geometry);
    split_heads(v_raw, v, kv_geometry);

    const float theta_scale =
        std::pow(model_->rope_freq_base, -2.0F / static_cast<float>(head_dim));

    rope(q, q_geometry, theta_scale);
    rope(k, kv_geometry, theta_scale);

    norm(q, gpu_layer.attn_q_norm, qn,
         norm_launch{
             .rows = seq * n_head,
             .dim = head_dim,
             .eps = model_->rms_eps,
             .src_off = 0U,
         });

    norm(k, gpu_layer.attn_k_norm, kn,
         norm_launch{
             .rows = seq * n_kv_head,
             .dim = head_dim,
             .eps = model_->rms_eps,
             .src_off = 0U,
         });

    return attention_projection{.qn = qn, .kn = kn, .v = v};
}

void gpu_layer_executor::attention_mix(const layer_state &gpu_layer,
                                       const mix_launch &location,
                                       const attention_projection &projected) {
    const std::uint32_t index = location.index;
    const std::uint32_t rows = location.rows;

    const std::uint32_t n_embd = model_->n_embd;
    const std::uint32_t head_dim = model_->head_dim;
    const std::uint32_t n_head = model_->n_head;
    const std::uint32_t n_kv_head = model_->n_kv_head;
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t max_seq = model_->context_size;
    const std::uint32_t seq = rows;

    const std::span<ops::kv_cache> caches{model_->caches, model_->n_layer};
    ops::kv_cache &cache = caches.subspan(index, 1).front();
    const auto n_kv = static_cast<std::uint32_t>(cache.n_kv());

    {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = n_kv_head;
        params.aux0 = n_kv;
        params.aux1 = max_seq;

        const auto bindings = std::to_array<gpu::binding>({
            gpu::binding{.slot = 1, .buffer = projected.kn},
            gpu::binding{.slot = 2, .buffer = projected.v},
            gpu::binding{.slot = 5, .buffer = gpu_layer.cache},
            gpu::binding{.slot = 6, .buffer = gpu_layer.v_cache},
        });

        device_->dispatch("kv_append", groups(head_dim), seq, n_kv_head, params,
                          bindings);
    }

    cache.set_n_kv(cache.n_kv() + static_cast<std::int32_t>(seq));

    const gpu::buffer_id attended = alloc_rows(rows, hidden);

    // The plain attention kernel indexes its scratch as [head, query, max_seq],
    // so one buffer serves every layer of the pass.
    if (pass_->scores == 0) {
        const std::size_t scores_bytes =
            static_cast<std::size_t>(n_head) * seq * max_seq * sizeof(float);

        if (scores_bytes > translation_compute_bytes) {
            log_sink::record(
                manotete_log_level::Error, manotete_log_stage::ArenaOverflow,
                static_cast<std::int64_t>(scores_bytes),
                static_cast<std::int64_t>(device_->arena_allocated_bytes()),
                static_cast<std::int64_t>(translation_compute_bytes));

            throw std::runtime_error(
                "attention scores exceed the compute budget");
        }

        pass_->scores =
            device_->arena_alloc(scores_bytes, gpu::buffer_owner::Translation);
    }

    {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = n_head;
        params.aux0 = static_cast<std::uint32_t>(cache.n_kv());
        params.aux1 = max_seq;
        params.aux2 = n_kv_head;
        params.scale = 1.0F / std::sqrt(static_cast<float>(head_dim));

        const auto bindings = std::to_array<gpu::binding>({
            gpu::binding{.slot = 1, .buffer = projected.qn},
            gpu::binding{.slot = 2, .buffer = gpu_layer.cache},
            gpu::binding{.slot = 3, .buffer = gpu_layer.v_cache},
            gpu::binding{.slot = 5, .buffer = attended},
            gpu::binding{.slot = 7, .buffer = pass_->scores},
        });

        device_->dispatch("attention_kv", n_head, seq, 1U, params, bindings);
    }

    const gpu::buffer_id merged = alloc_rows(rows, n_embd);

    merge_heads(
        attended, merged,
        head_geometry{.rows = seq, .head_dim = head_dim, .heads = n_head});

    const gpu::buffer_id attn_delta = alloc_rows(rows, n_embd);

    matmul(merged, gpu_layer.attn_output, gpu_layer.attn_output_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_embd},
           attn_delta);

    commit_residual(rows, n_embd, attn_delta);
}

void gpu_layer_executor::ffn_stage(const layer_state &gpu_layer,
                                   std::uint32_t rows) {
    const std::uint32_t n_embd = model_->n_embd;
    const std::uint32_t n_ff = model_->n_ff;
    const std::uint32_t seq = rows;

    const gpu::buffer_id normed_ffn = alloc_rows(rows, n_embd);

    norm(pass_->x.at(pass_->x_current), gpu_layer.ffn_norm, normed_ffn,
         norm_launch{
             .rows = seq,
             .dim = n_embd,
             .eps = model_->rms_eps,
             .src_off = 0U,
         });

    const gpu::buffer_id gate = alloc_rows(rows, n_ff);
    const gpu::buffer_id up = alloc_rows(rows, n_ff);
    const gpu::buffer_id hidden_buf = alloc_rows(rows, n_ff);
    const gpu::buffer_id ffn_delta = alloc_rows(rows, n_embd);

    matmul(normed_ffn, gpu_layer.ffn_gate, gpu_layer.ffn_gate_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_ff}, gate);

    matmul(normed_ffn, gpu_layer.ffn_up, gpu_layer.ffn_up_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_ff}, up);

    swiglu(gate, up,
           elementwise_write{.out = hidden_buf, .count = rows * n_ff});

    matmul(hidden_buf, gpu_layer.ffn_down, gpu_layer.ffn_down_type,
           matmul_shape{.rows = seq, .in_dim = n_ff, .out_dim = n_embd},
           ffn_delta);

    commit_residual(rows, n_embd, ffn_delta);
}
} // namespace manotete::inference::translate
