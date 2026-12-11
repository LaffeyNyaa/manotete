#include <cmath>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/tts/gpu_pipeline.h"

namespace manotete::inference::tts {
namespace {
std::uint32_t copy_groups(std::uint64_t count) {
    return static_cast<std::uint32_t>((count + 63u) / 64u);
}

gpu::device &device_of(pipeline &tg) { return *tg.device; }
} // namespace

bool copy(pipeline &tg, const copy_extent &region) {
    try {
        gpu::param_block params{};
        params.rows = region.rows;
        params.dim = region.row_elems;
        params.aux0 = region.src_off;
        params.aux1 = region.dst_off;
        params.aux2 = region.src_stride;
        params.aux3 = region.dst_stride;
        const gpu::binding bindings[] = {{1, region.src}, {5, region.dst}};

        device_of(tg).dispatch(
            "copy",
            copy_groups(static_cast<std::uint64_t>(region.rows) *
                        region.row_elems),
            1u, 1u, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rms_norm(pipeline &tg, const rms_norm_extent &norm) {
    try {
        gpu::param_block params{};
        params.rows = norm.rows;
        params.dim = norm.dim;
        params.eps = norm.eps;
        params.aux0 = norm.src_off;

        const gpu::binding bindings[] = {
            {1, norm.x}, {2, norm.weight}, {5, norm.out}};

        device_of(tg).dispatch("rms_norm", norm.rows, 1u, 1u, params, bindings);
        return true;
    } catch (...) {
        return false;
    }
}

bool matmul(pipeline &tg, const matmul_extent &product) {
    try {
        const std::uint32_t in_dim = product.in_dim;
        const std::uint32_t out_dim = product.out_dim;
        const std::uint32_t rows = product.rows;

        gpu::param_block params{};
        params.rows = rows;
        params.dim = in_dim;
        params.out = out_dim;
        params.flags = static_cast<std::uint32_t>(product.wt);

        switch (product.wt) {
        case ops::weight_type::F32:
        case ops::weight_type::F16:
            params.aux0 = product.row_offset * in_dim;
            break;
        case ops::weight_type::Q4K:
            params.aux1 = product.row_offset * (in_dim / 256u) * 144u;
            break;
        case ops::weight_type::Q6K:
            params.aux1 = product.row_offset * (in_dim / 256u) * 210u;
            break;
        default:
            return false;
        }

        params.aux2 = ops::matmul_wave_rows(product.wt, out_dim);
        params.aux3 = ops::matmul_seq_tile(product.wt, out_dim, rows);

        const gpu::binding bindings[] = {
            {1, product.x}, {2, product.weights}, {5, product.out}};

        device_of(tg).dispatch(
            "matmul", ops::matmul_groups(product.wt, out_dim),
            ops::matmul_seq_groups(product.wt, out_dim, rows), 1u, params,
            bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool split_heads(pipeline &tg, const head_repack_extent &repack) {
    try {
        gpu::param_block params{};
        params.rows = repack.seq;
        params.dim = repack.head_dim;
        params.out = repack.heads;
        const gpu::binding bindings[] = {{1, repack.src}, {5, repack.dst}};

        device_of(tg).dispatch(
            "split_heads",
            copy_groups(static_cast<std::uint64_t>(repack.heads) * repack.seq *
                        repack.head_dim),
            1u, 1u, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool merge_heads(pipeline &tg, const head_repack_extent &repack) {
    try {
        gpu::param_block params{};
        params.rows = repack.seq;
        params.dim = repack.head_dim;
        params.out = repack.heads;
        const gpu::binding bindings[] = {{1, repack.src}, {5, repack.dst}};

        device_of(tg).dispatch(
            "merge_heads",
            copy_groups(static_cast<std::uint64_t>(repack.heads) * repack.seq *
                        repack.head_dim),
            1u, 1u, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rope(pipeline &tg, const rope_extent &spec) {
    try {
        gpu::param_block params{};
        params.rows = spec.rows;
        params.dim = spec.head_dim;
        params.out = spec.heads;
        params.scale = spec.theta_scale;
        const gpu::binding bindings[] = {{1, spec.x}, {2, tg.positions}};

        device_of(tg).dispatch("rope_1d", copy_groups(spec.head_dim / 2u),
                               spec.rows, spec.heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool kv_append(pipeline &tg, const kv_append_extent &append) {
    try {
        gpu::param_block params{};
        params.rows = append.seq;
        params.dim = append.head_dim;
        params.out = append.kv_heads;
        params.aux0 = append.n_kv;
        params.aux1 = append.max_seq;

        const gpu::binding bindings[] = {{1, append.k},
                                         {2, append.v},
                                         {5, append.k_cache},
                                         {6, append.v_cache}};

        device_of(tg).dispatch("kv_append", copy_groups(append.head_dim),
                               append.seq, append.kv_heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool attention(pipeline &tg, const attention_extent &attn) {
    try {
        gpu::param_block params{};
        params.rows = attn.seq;
        params.dim = attn.head_dim;
        params.out = attn.heads;
        params.aux0 = attn.n_kv;
        params.aux1 = attn.max_seq;
        params.aux2 = attn.kv_heads;
        params.flags = 1;
        params.scale = 1.0f / std::sqrt(static_cast<float>(attn.head_dim));

        const gpu::binding bindings[] = {
            {1, attn.q}, {2, attn.k_cache}, {3, attn.v_cache}, {5, attn.out}};

        device_of(tg).dispatch("attention_kv", attn.heads, attn.seq, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool add(pipeline &tg, const add_extent &terms) {
    try {
        gpu::param_block params{};
        params.rows = terms.count;

        const gpu::binding bindings[] = {
            {1, terms.a}, {2, terms.b}, {5, terms.out}};

        device_of(tg).dispatch("add", copy_groups(terms.count), 1u, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool swiglu(pipeline &tg, const swiglu_extent &terms) {
    try {
        gpu::param_block params{};
        params.rows = terms.count;

        const gpu::binding bindings[] = {
            {1, terms.gate}, {2, terms.up}, {5, terms.out}};

        device_of(tg).dispatch("swiglu", copy_groups(terms.count), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}
} // namespace manotete::inference::tts
