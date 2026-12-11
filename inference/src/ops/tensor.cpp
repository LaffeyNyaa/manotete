#include "manotete/inference/ops/tensor.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

#include "manotete/inference/log.h"

namespace manotete::inference::ops {
namespace {
void report_overflow(std::size_t size, std::size_t used, std::size_t capacity) {
    log_record(manotete_log_level::Error, manotete_log_stage::ArenaOverflow,
               static_cast<std::int64_t>(size), static_cast<std::int64_t>(used),
               static_cast<std::int64_t>(capacity));
}
} // namespace

struct arena::impl {
    unsigned char *data = nullptr;
    std::size_t capacity = 0;
    std::size_t used = 0;
};

arena::arena() : impl_(std::make_unique<impl>()) {}

arena::arena(void *buffer, std::size_t capacity)
    : impl_(std::make_unique<impl>()) {
    impl_->data = static_cast<unsigned char *>(buffer);
    impl_->capacity = capacity;
}

arena::~arena() = default;

arena::arena(arena &&other) noexcept = default;
arena &arena::operator=(arena &&other) noexcept = default;

void *arena::alloc(std::size_t size) {
    impl &memory = *impl_;

    if (memory.data == nullptr) {
        report_overflow(size, memory.used, memory.capacity);
        throw std::bad_alloc();
    }

    const std::size_t used = (memory.used + static_cast<std::size_t>(15)) &
                             ~static_cast<std::size_t>(15);

    if (used > memory.capacity || size > memory.capacity - used) {
        report_overflow(size, used, memory.capacity);
        throw std::bad_alloc();
    }

    memory.used = used + size;
    return memory.data + used;
}

void arena::reset() { impl_->used = 0; }

void arena::rewind(std::size_t used) { impl_->used = used; }

std::size_t arena::capacity() const { return impl_->capacity; }

std::size_t arena::used() const { return impl_->used; }

void copy(const float *src, int count, float *dst) {
    std::memcpy(dst, src, static_cast<std::size_t>(count) * sizeof(float));
}

void fill(float *dst, const fill_request &request) {
    for (int i = 0; i < request.count; ++i) {
        dst[i] = request.value;
    }
}

void add(const float *a, const float *b, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i] = a[i] + b[i];
    }
}

void mul(const float *a, const float *b, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i] = a[i] * b[i];
    }
}

void silu(const float *x, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i] = x[i] / (1.0f + std::exp(-x[i]));
    }
}

void sigmoid(const float *x, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i] = 1.0f / (1.0f + std::exp(-x[i]));
    }
}

void tanh(const float *x, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i] = std::tanh(x[i]);
    }
}

void swiglu(const swiglu_inputs &inputs, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        const float g = inputs.gate[i];
        out[i] = (g / (1.0f + std::exp(-g))) * inputs.up[i];
    }
}

void softmax(float *x, int count) {
    if (count <= 0) {
        return;
    }

    float max = x[0];

    for (int i = 1; i < count; ++i) {
        if (x[i] > max) {
            max = x[i];
        }
    }

    double sum = 0.0;

    for (int i = 0; i < count; ++i) {
        x[i] = std::exp(x[i] - max);
        sum += static_cast<double>(x[i]);
    }

    const float inv = static_cast<float>(1.0 / sum);

    for (int i = 0; i < count; ++i) {
        x[i] *= inv;
    }
}

void rms_norm(const rms_norm_inputs &inputs, const norm_shape &shape,
              float *out) {
    for (int r = 0; r < shape.rows; ++r) {
        const float *row = inputs.x + static_cast<std::size_t>(r) * shape.dim;
        double sum = 0.0;

        for (int i = 0; i < shape.dim; ++i) {
            sum += static_cast<double>(row[i] * row[i]);
        }

        const float mean = static_cast<float>(sum / shape.dim);
        const float scale = 1.0f / std::sqrt(mean + shape.eps);
        float *dst = out + static_cast<std::size_t>(r) * shape.dim;

        for (int i = 0; i < shape.dim; ++i) {
            dst[i] = row[i] * scale * inputs.weight[i];
        }
    }
}

void layer_norm(const layer_norm_inputs &inputs, const norm_shape &shape,
                float *out) {
    for (int r = 0; r < shape.rows; ++r) {
        const float *row = inputs.x + static_cast<std::size_t>(r) * shape.dim;
        double sum = 0.0;

        for (int i = 0; i < shape.dim; ++i) {
            sum += static_cast<double>(row[i]);
        }

        const float mean = static_cast<float>(sum / shape.dim);
        double sum_sq = 0.0;

        for (int i = 0; i < shape.dim; ++i) {
            const float v = row[i] - mean;
            sum_sq += static_cast<double>(v * v);
        }

        const float variance = static_cast<float>(sum_sq / shape.dim);
        const float scale = 1.0f / std::sqrt(variance + shape.eps);
        float *dst = out + static_cast<std::size_t>(r) * shape.dim;

        for (int i = 0; i < shape.dim; ++i) {
            const float v = row[i] - mean;
            float y = v * scale;

            if (inputs.weight != nullptr) {
                y *= inputs.weight[i];
            }

            if (inputs.bias != nullptr) {
                y += inputs.bias[i];
            }

            dst[i] = y;
        }
    }
}

void embedding_gather(const float *table, int hidden,
                      const std::int32_t *tokens, int seq, float *out) {
    for (int t = 0; t < seq; ++t) {
        std::memcpy(out + static_cast<std::size_t>(t) * hidden,
                    table + static_cast<std::size_t>(tokens[t]) * hidden,
                    static_cast<std::size_t>(hidden) * sizeof(float));
    }
}

void split_heads(const float *src, const head_layout &layout, float *dst) {
    const int hidden = layout.n_head * layout.head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            std::memcpy(dst + (static_cast<std::size_t>(h) * layout.seq + t) *
                                  layout.head_dim,
                        src + static_cast<std::size_t>(t) * hidden +
                            static_cast<std::size_t>(h) * layout.head_dim,
                        static_cast<std::size_t>(layout.head_dim) *
                            sizeof(float));
        }
    }
}

void merge_heads(const float *src, const head_layout &layout, float *dst) {
    const int hidden = layout.n_head * layout.head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            std::memcpy(dst + static_cast<std::size_t>(t) * hidden +
                            static_cast<std::size_t>(h) * layout.head_dim,
                        src + (static_cast<std::size_t>(h) * layout.seq + t) *
                                  layout.head_dim,
                        static_cast<std::size_t>(layout.head_dim) *
                            sizeof(float));
        }
    }
}
} // namespace manotete::inference::ops
