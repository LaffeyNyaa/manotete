#include "manotete/inference/ops/tensor_view.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>

namespace manotete::inference::ops {
struct tensor_view::impl {
    float *data;
    int count;
};

tensor_view::tensor_view(float *data, int count)
    : impl_(std::make_unique<impl>(impl{.data = data, .count = count})) {}

tensor_view::~tensor_view() = default;

tensor_view::tensor_view(tensor_view &&other) noexcept = default;
tensor_view &tensor_view::operator=(tensor_view &&other) noexcept = default;

float *tensor_view::data() const { return impl_->data; }

int tensor_view::count() const { return impl_->count; }

void tensor_view::copy(const float *src, int count) {
    if (count <= 0) {
        return;
    }

    std::memcpy(impl_->data, src,
                static_cast<std::size_t>(count) * sizeof(float));
}

void tensor_view::fill(const fill_request &request) {
    if (request.count <= 0) {
        return;
    }

    const std::span<float> cells{impl_->data,
                                 static_cast<std::size_t>(request.count)};

    std::ranges::fill(cells, request.value);
}

void tensor_view::add(const pair_inputs &inputs, int count) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> lhs{inputs.a, size};
    const std::span<const float> rhs{inputs.b, size};
    const std::span<float> result{impl_->data, size};

    std::ranges::transform(lhs, rhs, result.begin(), std::plus<float>{});
}

void tensor_view::mul(const pair_inputs &inputs, int count) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> lhs{inputs.a, size};
    const std::span<const float> rhs{inputs.b, size};
    const std::span<float> result{impl_->data, size};

    std::ranges::transform(lhs, rhs, result.begin(), std::multiplies<float>{});
}

void tensor_view::silu(const float *x, int count) {
    if (count <= 0) {
        return;
    }

    const std::span<const float> source{x, static_cast<std::size_t>(count)};
    const std::span<float> result{impl_->data, static_cast<std::size_t>(count)};

    std::ranges::transform(source, result.begin(), [](float value) {
        return value / (1.0F + std::exp(-value));
    });
}

void tensor_view::sigmoid(const float *x, int count) {
    if (count <= 0) {
        return;
    }

    const std::span<const float> source{x, static_cast<std::size_t>(count)};
    const std::span<float> result{impl_->data, static_cast<std::size_t>(count)};

    std::ranges::transform(source, result.begin(), [](float value) {
        return 1.0F / (1.0F + std::exp(-value));
    });
}

void tensor_view::swiglu(const swiglu_inputs &inputs, int count) {
    if (count <= 0) {
        return;
    }

    const auto size = static_cast<std::size_t>(count);
    const std::span<const float> gate{inputs.gate, size};
    const std::span<const float> up{inputs.up, size};
    const std::span<float> result{impl_->data, size};

    std::ranges::transform(gate, up, result.begin(), [](float g, float u) {
        return (g / (1.0F + std::exp(-g))) * u;
    });
}

void tensor_view::softmax(int count) {
    if (count <= 0) {
        return;
    }

    const std::span<float> cells{impl_->data, static_cast<std::size_t>(count)};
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

void tensor_view::rms_norm(const rms_norm_inputs &inputs,
                           const norm_shape &shape) {
    if (shape.dim <= 0 || shape.rows <= 0) {
        return;
    }

    const auto dim = static_cast<std::size_t>(shape.dim);
    const auto rows = static_cast<std::size_t>(shape.rows);
    const std::span<const float> source{inputs.x, rows * dim};
    const std::span<const float> weight{inputs.weight, dim};
    const std::span<float> result{impl_->data, rows * dim};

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

void tensor_view::layer_norm(const layer_norm_inputs &inputs,
                             const norm_shape &shape) {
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

    const std::span<float> result{impl_->data, rows * dim};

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

void tensor_view::split_heads(const float *src, const head_layout &layout) {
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

            std::memcpy(
                std::next(impl_->data, static_cast<std::ptrdiff_t>(dst_index)),
                std::next(src, static_cast<std::ptrdiff_t>(src_index)),
                static_cast<std::size_t>(layout.head_dim) * sizeof(float));
        }
    }
}

void tensor_view::merge_heads(const float *src, const head_layout &layout) {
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

            std::memcpy(
                std::next(impl_->data, static_cast<std::ptrdiff_t>(dst_index)),
                std::next(src, static_cast<std::ptrdiff_t>(src_index)),
                static_cast<std::size_t>(layout.head_dim) * sizeof(float));
        }
    }
}
} // namespace manotete::inference::ops
