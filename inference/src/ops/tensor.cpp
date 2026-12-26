#include "manotete/inference/ops/tensor.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <new>
#include <ranges>
#include <span>

#include "manotete/inference/log_sink.h"

namespace manotete::inference::ops {
struct arena::impl {
    std::byte *data = nullptr;
    std::size_t capacity = 0;
    std::size_t used = 0;
};

arena::arena() : impl_(std::make_unique<impl>()) {}

arena::arena(std::span<std::byte> buffer) : impl_(std::make_unique<impl>()) {
    impl_->data = buffer.data();
    impl_->capacity = buffer.size();
}

arena::~arena() = default;

arena::arena(arena &&other) noexcept = default;
arena &arena::operator=(arena &&other) noexcept = default;

/// @throws std::bad_alloc on failure.
void *arena::alloc(std::size_t size) {
    impl &memory = *impl_;

    if (memory.data == nullptr) {
        log_sink::record(manotete_log_level::Error,
                         manotete_log_stage::ArenaOverflow,
                         static_cast<std::int64_t>(size),
                         static_cast<std::int64_t>(memory.used),
                         static_cast<std::int64_t>(memory.capacity));

        throw std::bad_alloc();
    }

    const std::size_t used = (memory.used + static_cast<std::size_t>(15)) &
                             ~static_cast<std::size_t>(15);

    if (used > memory.capacity || size > memory.capacity - used) {
        log_sink::record(
            manotete_log_level::Error, manotete_log_stage::ArenaOverflow,
            static_cast<std::int64_t>(size), static_cast<std::int64_t>(used),
            static_cast<std::int64_t>(memory.capacity));

        throw std::bad_alloc();
    }

    memory.used = used + size;

    return std::next(memory.data, static_cast<std::ptrdiff_t>(used));
}

void arena::reset() { impl_->used = 0; }

void arena::rewind(std::size_t used) { impl_->used = used; }

std::size_t arena::capacity() const { return impl_->capacity; }

std::size_t arena::used() const { return impl_->used; }

void copy(const float *src, int count, float *dst) {
    if (count <= 0) {
        return;
    }

    std::memcpy(dst, src, static_cast<std::size_t>(count) * sizeof(float));
}

void fill(float *dst, const fill_request &request) {
    if (request.count <= 0) {
        return;
    }

    const std::span<float> cells{dst, static_cast<std::size_t>(request.count)};
    std::ranges::fill(cells, request.value);
}

void add(const pair_inputs &inputs, int count, float *out) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> lhs{inputs.a, size};
    const std::span<const float> rhs{inputs.b, size};
    const std::span<float> result{out, size};

    std::ranges::transform(lhs, rhs, result.begin(), std::plus<float>{});
}

void mul(const pair_inputs &inputs, int count, float *out) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> lhs{inputs.a, size};
    const std::span<const float> rhs{inputs.b, size};
    const std::span<float> result{out, size};

    std::ranges::transform(lhs, rhs, result.begin(), std::multiplies<float>{});
}

void silu(const float *x, int count, float *out) {
    if (count <= 0) {
        return;
    }

    const std::span<const float> source{x, static_cast<std::size_t>(count)};
    const std::span<float> result{out, static_cast<std::size_t>(count)};

    std::ranges::transform(source, result.begin(), [](float value) {
        return value / (1.0F + std::exp(-value));
    });
}

void sigmoid(const float *x, int count, float *out) {
    if (count <= 0) {
        return;
    }

    const std::span<const float> source{x, static_cast<std::size_t>(count)};
    const std::span<float> result{out, static_cast<std::size_t>(count)};

    std::ranges::transform(source, result.begin(), [](float value) {
        return 1.0F / (1.0F + std::exp(-value));
    });
}

void swiglu(const swiglu_inputs &inputs, int count, float *out) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> gate{inputs.gate, size};
    const std::span<const float> up{inputs.up, size};
    const std::span<float> result{out, size};

    std::ranges::transform(gate, up, result.begin(), [](float g, float u) {
        return (g / (1.0F + std::exp(-g))) * u;
    });
}

void softmax(float *x, int count) {
    if (count <= 0) {
        return;
    }

    const std::span<float> cells{x, static_cast<std::size_t>(count)};
    const float max = *std::ranges::max_element(cells);

    double sum = 0.0;

    for (float &value : cells) {
        value = std::exp(value - max);
        sum += static_cast<double>(value);
    }

    const auto inv = static_cast<float>(1.0 / sum);

    for (float &value : cells) {
        value *= inv;
    }
}

void rms_norm(const rms_norm_inputs &inputs, const norm_shape &shape,
              float *out) {
    if (shape.dim <= 0 || shape.rows <= 0) {
        return;
    }

    const auto dim = static_cast<std::size_t>(shape.dim);
    const auto rows = static_cast<std::size_t>(shape.rows);
    const std::span<const float> source{inputs.x, rows * dim};
    const std::span<const float> weight{inputs.weight, dim};
    const std::span<float> result{out, rows * dim};

    for (std::size_t r = 0; r != rows; ++r) {
        const std::span<const float> row = source.subspan(r * dim, dim);
        double sum = 0.0;

        for (const float value : row) {
            sum += static_cast<double>(value * value);
        }

        const auto mean = static_cast<float>(sum / shape.dim);
        const float scale = 1.0F / std::sqrt(mean + shape.eps);
        const std::span<float> dst = result.subspan(r * dim, dim);
        auto wc = weight.begin();
        auto dc = dst.begin();

        for (const float value : row) {
            *dc++ = value * scale * *wc++;
        }
    }
}

void layer_norm(const layer_norm_inputs &inputs, const norm_shape &shape,
                float *out) {
    if (shape.dim <= 0 || shape.rows <= 0) {
        return;
    }

    const auto dim = static_cast<std::size_t>(shape.dim);
    const auto rows = static_cast<std::size_t>(shape.rows);
    const std::span<const float> source{inputs.x, rows * dim};

    const std::span<const float> weight{inputs.weight,
                                        inputs.weight != nullptr ? dim : 0};

    const std::span<const float> bias{inputs.bias,
                                      inputs.bias != nullptr ? dim : 0};

    const std::span<float> result{out, rows * dim};

    for (std::size_t r = 0; r != rows; ++r) {
        const std::span<const float> row = source.subspan(r * dim, dim);
        double sum = 0.0;

        for (const float value : row) {
            sum += static_cast<double>(value);
        }

        const auto mean = static_cast<float>(sum / shape.dim);
        double sum_sq = 0.0;

        for (const float value : row) {
            const float v = value - mean;
            sum_sq += static_cast<double>(v * v);
        }

        const auto variance = static_cast<float>(sum_sq / shape.dim);
        const float scale = 1.0F / std::sqrt(variance + shape.eps);
        const std::span<float> dst = result.subspan(r * dim, dim);

        for (std::size_t i = 0; i != dim; ++i) {
            const float v = row.subspan(i, 1).front() - mean;
            float y = v * scale;

            if (inputs.weight != nullptr) {
                y *= weight.subspan(i, 1).front();
            }

            if (inputs.bias != nullptr) {
                y += bias.subspan(i, 1).front();
            }

            dst.subspan(i, 1).front() = y;
        }
    }
}

void split_heads(const float *src, const head_layout &layout, float *dst) {
    if (layout.n_head <= 0 || layout.seq <= 0 || layout.head_dim <= 0) {
        return;
    }

    const int hidden = layout.n_head * layout.head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            const std::size_t dst_index =
                ((static_cast<std::size_t>(h) *
                  static_cast<std::size_t>(layout.seq)) +
                 static_cast<std::size_t>(t)) *
                static_cast<std::size_t>(layout.head_dim);

            const std::size_t src_index =
                (static_cast<std::size_t>(t) *
                 static_cast<std::size_t>(hidden)) +
                (static_cast<std::size_t>(h) *
                 static_cast<std::size_t>(layout.head_dim));

            std::memcpy(std::next(dst, static_cast<std::ptrdiff_t>(dst_index)),
                        std::next(src, static_cast<std::ptrdiff_t>(src_index)),
                        static_cast<std::size_t>(layout.head_dim) *
                            sizeof(float));
        }
    }
}

void merge_heads(const float *src, const head_layout &layout, float *dst) {
    if (layout.n_head <= 0 || layout.seq <= 0 || layout.head_dim <= 0) {
        return;
    }

    const int hidden = layout.n_head * layout.head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            const std::size_t src_index =
                ((static_cast<std::size_t>(h) *
                  static_cast<std::size_t>(layout.seq)) +
                 static_cast<std::size_t>(t)) *
                static_cast<std::size_t>(layout.head_dim);

            const std::size_t dst_index =
                (static_cast<std::size_t>(t) *
                 static_cast<std::size_t>(hidden)) +
                (static_cast<std::size_t>(h) *
                 static_cast<std::size_t>(layout.head_dim));

            std::memcpy(std::next(dst, static_cast<std::ptrdiff_t>(dst_index)),
                        std::next(src, static_cast<std::ptrdiff_t>(src_index)),
                        static_cast<std::size_t>(layout.head_dim) *
                            sizeof(float));
        }
    }
}
} // namespace manotete::inference::ops
