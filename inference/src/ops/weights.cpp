#include "manotete/inference/ops/weights.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>

#include "manotete/inference/ops/dequantizer.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
packed_weight::~packed_weight() { destroy(); }

packed_weight::packed_weight(packed_weight &&other) noexcept
    : data_(other.data_), type_(other.type_) {
    other.data_ = nullptr;
    other.type_ = weight_type::F32;
}

packed_weight &packed_weight::operator=(packed_weight &&other) noexcept {
    if (this != &other) {
        destroy();
        data_ = other.data_;
        type_ = other.type_;
        other.data_ = nullptr;
        other.type_ = weight_type::F32;
    }

    return *this;
}

void packed_weight::reset(void *data, weight_type type) {
    destroy();
    data_ = data;
    type_ = type;
}

void packed_weight::destroy() {
    // std::unique_ptr<unsigned char[]> is the owning array form here.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
    delete[] static_cast<unsigned char *>(data_);
    data_ = nullptr;
    type_ = weight_type::F32;
}

void *packed_weight::data() const { return data_; }

weight_type packed_weight::type() const { return type_; }

std::size_t packed_weight::bytes(std::uint64_t row_elems,
                                 std::uint64_t rows) const {
    const weight_row_span span{.row_elems = row_elems, .row_offset = rows};
    return weight_row_offset(type_, span);
}

void packed_weight::row(std::uint64_t row_elems, std::uint64_t row,
                        float *dst) const {
    const char *base = static_cast<const char *>(data_);

    if (type_ == weight_type::F32) {
        std::memcpy(dst,
                    std::next(base, static_cast<std::ptrdiff_t>(
                                        row * row_elems * 4ULL)),
                    static_cast<std::size_t>(row_elems) * sizeof(float));

        return;
    }

    if (type_ == weight_type::F16) {
        dequantizer{dst}.f16(std::next(base, static_cast<std::ptrdiff_t>(
                                                 row * row_elems * 2ULL)),
                             row_elems);

        return;
    }

    const row_window window{.row_begin = row, .row_count = 1};
    dequantizer{dst}.rows(base, type_, row_elems, window);
}

std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems) {
    switch (type) {
    case weight_type::F32:
        return static_cast<std::size_t>(row_elems) * 4U;
    case weight_type::F16:
        return static_cast<std::size_t>(row_elems) * 2U;
    case weight_type::Q4K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q4_k_block_bytes;
    case weight_type::Q6K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q6_k_block_bytes;
    }

    return 0;
}

std::size_t weight_row_offset(weight_type type, const weight_row_span &span) {
    const std::size_t bytes = weight_row_bytes(type, span.row_elems);
    return bytes * static_cast<std::size_t>(span.row_offset);
}
} // namespace manotete::inference::ops
