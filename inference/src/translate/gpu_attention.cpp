#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/log.h"
#include "manotete/inference/session.h"
#include "manotete/inference/translate/gpu_pipeline_internal.h"

namespace manotete::inference::translate {
/// The projection half of a layer: normalises the carried state, then
/// projects and rotates the query and key the mix stage gathers with.
attention_projection attention_project(gpu::device &device,
                                       const model_view &model,
                                       pass_state &pass,
                                       const layer_state &gpu_layer,
                                       std::uint32_t rows) {
    const std::uint32_t n_embd = model.n_embd;
    const std::uint32_t head_dim = model.head_dim;
    const std::uint32_t n_head = model.n_head;
    const std::uint32_t n_kv_head = model.n_kv_head;
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_dim = n_kv_head * head_dim;
    const std::uint32_t seq = rows;

    const std::size_t x_bytes =
        static_cast<std::size_t>(rows) * n_embd * sizeof(float);

    const gpu::buffer_id normed =
        device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

    norm(device, pass.x.at(pass.x_current), gpu_layer.attn_norm, normed,
         norm_launch{
             .rows = seq,
             .dim = n_embd,
             .eps = model.rms_eps,
             .src_off = 0U,
         });

    const gpu::buffer_id q_raw = device.arena_alloc(
        static_cast<std::size_t>(rows) * hidden * sizeof(float),
        gpu::buffer_owner::Translation);

    const gpu::buffer_id raw = device.arena_alloc(
        static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
        gpu::buffer_owner::Translation);

    const gpu::buffer_id v_raw = device.arena_alloc(
        static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
        gpu::buffer_owner::Translation);

    matmul(device, normed, gpu_layer.attn_q, gpu_layer.attn_q_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = hidden},
           q_raw);

    matmul(device, normed, gpu_layer.attn_k, gpu_layer.attn_k_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = kv_dim}, raw);

    matmul(device, normed, gpu_layer.attn_v, gpu_layer.attn_v_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = kv_dim},
           v_raw);

    const gpu::buffer_id q = device.arena_alloc(static_cast<std::size_t>(rows) *
                                                    hidden * sizeof(float),
                                                gpu::buffer_owner::Translation);

    const gpu::buffer_id qn = device.arena_alloc(
        static_cast<std::size_t>(rows) * hidden * sizeof(float),
        gpu::buffer_owner::Translation);

    const gpu::buffer_id k = device.arena_alloc(static_cast<std::size_t>(rows) *
                                                    kv_dim * sizeof(float),
                                                gpu::buffer_owner::Translation);

    const gpu::buffer_id kn = device.arena_alloc(
        static_cast<std::size_t>(rows) * kv_dim * sizeof(float),
        gpu::buffer_owner::Translation);

    const gpu::buffer_id v = device.arena_alloc(static_cast<std::size_t>(rows) *
                                                    kv_dim * sizeof(float),
                                                gpu::buffer_owner::Translation);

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

    split_heads(device, q_raw, q, q_geometry);
    split_heads(device, raw, k, kv_geometry);
    split_heads(device, v_raw, v, kv_geometry);

    const float theta_scale =
        std::pow(model.rope_freq_base, -2.0F / static_cast<float>(head_dim));

    rope(device, q, pass.positions, q_geometry, theta_scale);
    rope(device, k, pass.positions, kv_geometry, theta_scale);

    norm(device, q, gpu_layer.attn_q_norm, qn,
         norm_launch{
             .rows = seq * n_head,
             .dim = head_dim,
             .eps = model.rms_eps,
             .src_off = 0U,
         });

    norm(device, k, gpu_layer.attn_k_norm, kn,
         norm_launch{
             .rows = seq * n_kv_head,
             .dim = head_dim,
             .eps = model.rms_eps,
             .src_off = 0U,
         });

    return attention_projection{.qn = qn, .kn = kn, .v = v};
}

/// The cache append, the attention gather and the output projection, whose
/// delta lands on the carried state.
void attention_mix(gpu::device &device, const model_view &model,
                   pass_state &pass, const layer_state &gpu_layer,
                   const mix_launch &location,
                   const attention_projection &projected) {
    const std::uint32_t index = location.index;
    const std::uint32_t rows = location.rows;

    const gpu::buffer_id qn = projected.qn;
    const gpu::buffer_id kn = projected.kn;
    const gpu::buffer_id v = projected.v;

    const std::uint32_t n_embd = model.n_embd;
    const std::uint32_t head_dim = model.head_dim;
    const std::uint32_t n_head = model.n_head;
    const std::uint32_t n_kv_head = model.n_kv_head;
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t max_seq = model.context_size;
    const std::uint32_t seq = rows;

    const std::size_t x_bytes =
        static_cast<std::size_t>(rows) * n_embd * sizeof(float);

    const std::span<ops::kv_cache> caches{model.caches, model.n_layer};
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
            gpu::binding{.slot = 1, .buffer = kn},
            gpu::binding{.slot = 2, .buffer = v},
            gpu::binding{.slot = 5, .buffer = gpu_layer.cache},
            gpu::binding{.slot = 6, .buffer = gpu_layer.v_cache},
        });

        device.dispatch("kv_append", groups(head_dim), seq, n_kv_head, params,
                        bindings);
    }

    cache.set_n_kv(cache.n_kv() + static_cast<std::int32_t>(seq));

    const gpu::buffer_id attended = device.arena_alloc(
        static_cast<std::size_t>(rows) * hidden * sizeof(float),
        gpu::buffer_owner::Translation);

    // The plain attention kernel indexes its scratch as [head, query, max_seq],
    // so one buffer serves every layer of the pass.
    if (pass.scores == 0) {
        const std::size_t scores_bytes =
            static_cast<std::size_t>(n_head) * seq * max_seq * sizeof(float);

        if (scores_bytes > translation_compute_bytes) {
            manotete::inference::log_record(
                manotete_log_level::Error, manotete_log_stage::ArenaOverflow,
                static_cast<std::int64_t>(scores_bytes),
                static_cast<std::int64_t>(device.arena_allocated_bytes()),
                static_cast<std::int64_t>(translation_compute_bytes));

            throw std::runtime_error(
                "attention scores exceed the compute budget");
        }

        pass.scores =
            device.arena_alloc(scores_bytes, gpu::buffer_owner::Translation);
    }

    const gpu::buffer_id scores = pass.scores;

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
            gpu::binding{.slot = 1, .buffer = qn},
            gpu::binding{.slot = 2, .buffer = gpu_layer.cache},
            gpu::binding{.slot = 3, .buffer = gpu_layer.v_cache},
            gpu::binding{.slot = 5, .buffer = attended},
            gpu::binding{.slot = 7, .buffer = scores},
        });

        device.dispatch("attention_kv", n_head, seq, 1U, params, bindings);
    }

    const gpu::buffer_id merged =
        device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

    merge_heads(
        device, attended, merged,
        head_geometry{.rows = seq, .head_dim = head_dim, .heads = n_head});

    const gpu::buffer_id attn_delta =
        device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

    matmul(device, merged, gpu_layer.attn_output, gpu_layer.attn_output_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_embd},
           attn_delta);

    {
        const std::uint32_t next = 1U - pass.x_current;

        const gpu::buffer_id x_next = x_slot(device, pass, next, rows, n_embd);

        add(device, pass.x.at(pass.x_current), attn_delta,
            elementwise_write{.out = x_next, .count = rows * n_embd});

        pass.x_current = next;
    }
}
} // namespace manotete::inference::translate
