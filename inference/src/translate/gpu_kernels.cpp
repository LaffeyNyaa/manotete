#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/translate/gpu_pipeline_internal.h"

namespace manotete::inference::translate {
std::uint32_t groups(std::uint32_t count) { return (count + 63U) / 64U; }

void norm(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weight,
          gpu::buffer_id out, const norm_launch &shape) {
    const std::uint32_t rows = shape.rows;
    const std::uint32_t dim = shape.dim;
    const float eps = shape.eps;
    const std::uint32_t src_off = shape.src_off;

    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    params.eps = eps;
    params.aux0 = src_off;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = weight},
        gpu::binding{.slot = 5, .buffer = out},
    });

    device.dispatch("rms_norm", rows, 1U, 1U, params, bindings);
}

void matmul(gpu::device &device, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type type, const matmul_shape &shape,
            gpu::buffer_id out) {
    const std::uint32_t rows = shape.rows;
    const std::uint32_t in_dim = shape.in_dim;
    const std::uint32_t out_dim = shape.out_dim;

    gpu::param_block params{};
    params.rows = rows;
    params.dim = in_dim;
    params.out = out_dim;
    params.flags = static_cast<std::uint32_t>(type);
    params.aux2 = ops::matmul_wave_rows(type, out_dim);
    params.aux3 = ops::matmul_seq_tile(type, out_dim, rows);

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = weights},
        gpu::binding{.slot = 5, .buffer = out},
    });

    device.dispatch("matmul", ops::matmul_groups(type, out_dim),
                    ops::matmul_seq_groups(type, out_dim, rows), 1U, params,
                    bindings);
}

void split_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 const head_geometry &geometry) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = src},
        gpu::binding{.slot = 5, .buffer = dst},
    });

    device.dispatch("split_heads",
                    groups(geometry.heads * geometry.rows * geometry.head_dim),
                    1U, 1U, params, bindings);
}

void merge_heads(gpu::device &device, gpu::buffer_id src, gpu::buffer_id dst,
                 const head_geometry &geometry) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = src},
        gpu::binding{.slot = 5, .buffer = dst},
    });

    device.dispatch("merge_heads",
                    groups(geometry.heads * geometry.rows * geometry.head_dim),
                    1U, 1U, params, bindings);
}

void rope(gpu::device &device, gpu::buffer_id x, gpu::buffer_id positions,
          const head_geometry &geometry, float theta_scale) {
    gpu::param_block params{};
    params.rows = geometry.rows;
    params.dim = geometry.head_dim;
    params.out = geometry.heads;
    params.scale = theta_scale;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = x},
        gpu::binding{.slot = 2, .buffer = positions},
    });

    device.dispatch("rope_1d", groups(geometry.head_dim / 2U), geometry.rows,
                    geometry.heads, params, bindings);
}

void add(gpu::device &device, gpu::buffer_id a, gpu::buffer_id b,
         const elementwise_write &target) {
    const gpu::buffer_id out = target.out;
    const std::uint32_t count = target.count;

    gpu::param_block params{};
    params.rows = count;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = a},
        gpu::binding{.slot = 2, .buffer = b},
        gpu::binding{.slot = 5, .buffer = out},
    });

    device.dispatch("add", groups(count), 1U, 1U, params, bindings);
}

void swiglu(gpu::device &device, gpu::buffer_id gate, gpu::buffer_id up,
            const elementwise_write &target) {
    const gpu::buffer_id out = target.out;
    const std::uint32_t count = target.count;

    gpu::param_block params{};
    params.rows = count;

    const auto bindings = std::to_array<gpu::binding>({
        gpu::binding{.slot = 1, .buffer = gate},
        gpu::binding{.slot = 2, .buffer = up},
        gpu::binding{.slot = 5, .buffer = out},
    });

    device.dispatch("swiglu", groups(count), 1U, 1U, params, bindings);
}

gpu::buffer_id x_slot(gpu::device &device, pass_state &pass, std::uint32_t slot,
                      std::uint32_t rows, std::uint32_t n_embd) {
    if (pass.x.at(slot) == 0) {
        pass.x.at(slot) = device.arena_alloc(static_cast<std::size_t>(rows) *
                                                 n_embd * sizeof(float),
                                             gpu::buffer_owner::Translation);
    }

    return pass.x.at(slot);
}
} // namespace manotete::inference::translate
