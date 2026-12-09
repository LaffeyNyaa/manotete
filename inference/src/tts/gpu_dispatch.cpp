#include <cmath>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/tts/gpu_pipeline.h"

namespace manotete::inference::tts {

namespace {

constexpr std::uint32_t copy_groups(std::uint64_t count) {
    return static_cast<std::uint32_t>((count + 63u) / 64u);
}

gpu::device &device_of(pipeline &tg) { return *tg.device; }

} // namespace

bool copy(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
          std::uint32_t rows, std::uint32_t row_elems, std::uint32_t src_off,
          std::uint32_t dst_off, std::uint32_t src_stride,
          std::uint32_t dst_stride) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = row_elems;
        params.aux0 = src_off;
        params.aux1 = dst_off;
        params.aux2 = src_stride;
        params.aux3 = dst_stride;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("copy", copy_groups(rows * row_elems), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rms_norm(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weight,
              gpu::buffer_id out, std::uint32_t rows, std::uint32_t dim,
              float eps, std::uint32_t src_off) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = dim;
        params.eps = eps;
        params.aux0 = src_off;
        const gpu::binding bindings[] = {{1, x}, {2, weight}, {5, out}};
        device_of(tg).dispatch("rms_norm", rows, 1u, 1u, params, bindings);
        return true;
    } catch (...) {
        return false;
    }
}

bool matmul(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type wt, std::uint32_t rows, std::uint32_t in_dim,
            std::uint32_t out_dim, std::uint32_t row_offset,
            gpu::buffer_id out) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = in_dim;
        params.out = out_dim;
        params.flags = static_cast<std::uint32_t>(wt);

        switch (wt) {
        case ops::weight_type::F32:
        case ops::weight_type::F16:
            params.aux0 = row_offset * in_dim;
            break;
        case ops::weight_type::Q4K:
            params.aux1 = row_offset * (in_dim / 256u) * 144u;
            break;
        case ops::weight_type::Q6K:
            params.aux1 = row_offset * (in_dim / 256u) * 210u;
            break;
        default:
            return false;
        }

        params.aux2 = ops::matmul_wave_rows(wt, out_dim);
        params.aux3 = ops::matmul_seq_tile(wt, out_dim, rows);

        const gpu::binding bindings[] = {{1, x}, {2, weights}, {5, out}};

        device_of(tg).dispatch("matmul", ops::matmul_groups(wt, out_dim),
                               ops::matmul_seq_groups(wt, out_dim, rows), 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool split_heads(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t seq, std::uint32_t head_dim,
                 std::uint32_t heads) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("split_heads",
                               copy_groups(heads * seq * head_dim), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool merge_heads(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t seq, std::uint32_t head_dim,
                 std::uint32_t heads) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("merge_heads",
                               copy_groups(heads * seq * head_dim), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rope(pipeline &tg, gpu::buffer_id x, std::uint32_t rows,
          std::uint32_t head_dim, std::uint32_t heads, float theta_scale) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = head_dim;
        params.out = heads;
        params.scale = theta_scale;
        const gpu::binding bindings[] = {{1, x}, {2, tg.positions}};

        device_of(tg).dispatch("rope_1d", copy_groups(head_dim / 2u), rows,
                               heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool kv_append(pipeline &tg, gpu::buffer_id k, gpu::buffer_id v,
               gpu::buffer_id k_cache, gpu::buffer_id v_cache,
               std::uint32_t seq, std::uint32_t head_dim,
               std::uint32_t kv_heads, std::uint32_t n_kv,
               std::uint32_t max_seq) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = kv_heads;
        params.aux0 = n_kv;
        params.aux1 = max_seq;

        const gpu::binding bindings[] = {
            {1, k}, {2, v}, {5, k_cache}, {6, v_cache}};

        device_of(tg).dispatch("kv_append", copy_groups(head_dim), seq,
                               kv_heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool attention(pipeline &tg, gpu::buffer_id q, gpu::buffer_id k_cache,
               gpu::buffer_id v_cache, gpu::buffer_id out, std::uint32_t seq,
               std::uint32_t head_dim, std::uint32_t heads,
               std::uint32_t kv_heads, std::uint32_t n_kv,
               std::uint32_t max_seq) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        params.aux0 = n_kv;
        params.aux1 = max_seq;
        params.aux2 = kv_heads;
        params.flags = 1;
        params.scale = 1.0f / std::sqrt(static_cast<float>(head_dim));

        const gpu::binding bindings[] = {
            {1, q}, {2, k_cache}, {3, v_cache}, {5, out}};

        device_of(tg).dispatch("attention_kv", heads, seq, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool add(pipeline &tg, gpu::buffer_id a, gpu::buffer_id b, gpu::buffer_id out,
         std::uint32_t count) {
    try {
        gpu::param_block params{};
        params.rows = count;
        const gpu::binding bindings[] = {{1, a}, {2, b}, {5, out}};

        device_of(tg).dispatch("add", copy_groups(count), 1u, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool swiglu(pipeline &tg, gpu::buffer_id gate, gpu::buffer_id up,
            gpu::buffer_id out, std::uint32_t count) {
    try {
        gpu::param_block params{};
        params.rows = count;
        const gpu::binding bindings[] = {{1, gate}, {2, up}, {5, out}};

        device_of(tg).dispatch("swiglu", copy_groups(count), 1u, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

} // namespace manotete::inference::tts
