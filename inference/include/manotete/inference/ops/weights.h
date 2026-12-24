#ifndef MANOTETE_INFERENCE_OPS_WEIGHTS_H
#define MANOTETE_INFERENCE_OPS_WEIGHTS_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
/// A packed weight tensor in its stored form; owns its byte buffer.
class packed_weight {
  public:
    packed_weight() = default;
    ~packed_weight();

    packed_weight(packed_weight &&other) noexcept;
    packed_weight &operator=(packed_weight &&other) noexcept;

    packed_weight(const packed_weight &) = delete;
    packed_weight &operator=(const packed_weight &) = delete;

    /// Takes ownership of a raw weight buffer, releasing any previous one.
    /// @param data Owning buffer allocated with new unsigned char[].
    /// @param type Storage format of the buffer.
    void reset(void *data, weight_type type);

    /// Releases the owned buffer and resets the storage type to F32.
    void destroy();

    [[nodiscard]] void *data() const;
    [[nodiscard]] weight_type type() const;

    /// @return Device bytes one row span of this weight occupies.
    [[nodiscard]] std::size_t bytes(std::uint64_t row_elems,
                                    std::uint64_t rows) const;

    void row(std::uint64_t row_elems, std::uint64_t row, float *dst) const;

  private:
    void *data_ = nullptr;
    weight_type type_ = weight_type::F32;
};

std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems);

/// Packed so a row span's element count and row count cannot be swapped.
struct weight_row_span {
    std::uint64_t row_elems;
    std::uint64_t row_offset;
};

std::size_t weight_row_offset(weight_type type, const weight_row_span &span);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_WEIGHTS_H
