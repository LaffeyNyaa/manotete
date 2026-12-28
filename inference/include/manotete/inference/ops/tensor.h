#ifndef MANOTETE_INFERENCE_OPS_TENSOR_H
#define MANOTETE_INFERENCE_OPS_TENSOR_H

#include <cstddef>
#include <memory>
#include <span>

#include "manotete/inference/ops/tensor_types.h"

namespace manotete::inference::ops {
/// Bump allocator over a caller owned byte buffer. Allocations are 16 byte
/// aligned; a request that does not fit is logged and throws std::bad_alloc,
/// so no call site checks for a null result.
class arena {
  public:
    arena();
    explicit arena(std::span<std::byte> buffer);
    ~arena();

    arena(const arena &) = delete;
    arena &operator=(const arena &) = delete;
    arena(arena &&other) noexcept;
    arena &operator=(arena &&other) noexcept;

    void *alloc(std::size_t size);

    void reset();

    /// @param used Previously observed usage mark to restore.
    void rewind(std::size_t used);

    [[nodiscard]] std::size_t capacity() const;
    [[nodiscard]] std::size_t used() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_H
