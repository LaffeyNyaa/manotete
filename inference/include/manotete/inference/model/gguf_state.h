#ifndef MANOTETE_INFERENCE_MODEL_GGUF_STATE_H
#define MANOTETE_INFERENCE_MODEL_GGUF_STATE_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/gguf_state_types.h"
#include "manotete/inference/model/gguf_types.h"

#ifdef _WIN32
#define gguf_fseek _fseeki64
#define gguf_ftell _ftelli64
#else
#define gguf_fseek fseeko
#define gguf_ftell ftello
#endif

namespace manotete::inference::model {
/// The parsed container behind one gguf handle. The state owns one open
/// handle and never leaves its own storage, so relocating it cannot run the
/// index maps' potentially-throwing move on an unrecoverable path.
class gguf_state {
  public:
    gguf_state();
    ~gguf_state();

    gguf_state(const gguf_state &) = delete;
    gguf_state(gguf_state &&) = delete;
    gguf_state &operator=(const gguf_state &) = delete;
    gguf_state &operator=(gguf_state &&) = delete;

    /// @param path NUL-terminated path handed byte for byte to the C open
    /// call: whole strings or literals only, never slices.
    /// @throws std::runtime_error on IO or format errors.
    void open(std::string_view path);

    /// @param key Metadata key to look up.
    /// @return The parsed value, or nullptr when absent.
    /// @throws std::bad_alloc when a container or string grows.
    [[nodiscard]] const gguf_value *find_value(std::string_view key) const;

    /// @return The parsed tensor directory.
    [[nodiscard]] const std::vector<gguf_tensor> &tensors() const;

    /// @param name Tensor name to look up.
    /// @return The directory index, or std::nullopt when absent.
    /// @throws std::bad_alloc when a container or string grows.
    [[nodiscard]] std::optional<std::uint64_t>
    find_tensor(std::string_view name) const;

    /// Reads the raw bytes of one tensor into buffer, which must hold
    /// byte_size bytes.
    /// @throws std::invalid_argument on a null buffer, std::runtime_error on
    /// IO or range errors, or manotete::inference::cancelled_error.
    void read_tensor(const gguf_tensor &tensor, void *buffer) const;

    /// @return The dequantized tensor values.
    /// @throws std::runtime_error on IO, range or dequantization errors, or
    /// manotete::inference::cancelled_error.
    [[nodiscard]] std::vector<float>
    read_tensor_float(const gguf_tensor &tensor) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_STATE_H
