#ifndef MANOTETE_INFERENCE_MODEL_GGUF_H
#define MANOTETE_INFERENCE_MODEL_GGUF_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf_types.h"

namespace manotete::inference::model {
/// @param a First addend.
/// @param b Second addend.
/// @return The sum.
/// @throws std::runtime_error on unsigned overflow.
std::uint64_t gguf_add_u64(std::uint64_t a, std::uint64_t b);

/// @param a First factor.
/// @param b Second factor.
/// @return The product.
/// @throws std::runtime_error on unsigned overflow.
std::uint64_t gguf_mul_u64(std::uint64_t a, std::uint64_t b);

/// @param value Byte offset to round up.
/// @param alignment Power-of-two alignment.
/// @return The rounded-up offset.
/// @throws std::runtime_error on unsigned overflow.
std::uint64_t gguf_pad_u64(std::uint64_t value, std::uint64_t alignment);

/// Read only view of one GGUF container (versions 2 and 3). Metadata and the
/// tensor directory are parsed on construction; tensor payloads are read on
/// demand. IO and format errors throw std::runtime_error.
class gguf {
  public:
    /// The path goes straight into the platform's open call, so the view must
    /// be NUL-terminated: only views of whole strings or literals are usable,
    /// never slices.
    /// @throws std::bad_alloc when a container or string grows.
    explicit gguf(std::string_view path);

    ~gguf();

    gguf(const gguf &) = delete;
    gguf &operator=(const gguf &) = delete;
    gguf(gguf &&) = delete;
    gguf &operator=(gguf &&) = delete;

    [[nodiscard]] std::optional<std::uint32_t>
    get_u32(std::string_view key) const;

    [[nodiscard]] std::optional<std::uint64_t>
    get_u64(std::string_view key) const;

    [[nodiscard]] std::optional<std::int32_t>
    get_i32(std::string_view key) const;

    [[nodiscard]] std::optional<std::int64_t>
    get_i64(std::string_view key) const;

    [[nodiscard]] std::optional<float> get_f32(std::string_view key) const;

    [[nodiscard]] std::optional<double> get_f64(std::string_view key) const;

    [[nodiscard]] std::optional<bool> get_bool(std::string_view key) const;

    /// The view points into the parsed metadata and stays valid while the
    /// container lives.
    [[nodiscard]] std::optional<std::string_view>
    get_string(std::string_view key) const;

    [[nodiscard]] std::optional<std::vector<std::string_view>>
    get_string_array(std::string_view key) const;

    [[nodiscard]] std::optional<std::vector<std::int32_t>>
    get_i32_array(std::string_view key) const;

    [[nodiscard]] std::optional<std::vector<float>>
    get_f32_array(std::string_view key) const;

    [[nodiscard]] const gguf_tensor &tensor(std::uint64_t index) const;

    [[nodiscard]] std::optional<std::uint64_t>
    find_tensor(std::string_view name) const;

    /// @param buffer Destination holding at least `tensor.byte_size` bytes.
    void read_tensor(const gguf_tensor &tensor, void *buffer) const;

    /// Dequantizes a tensor into a new float array.
    /// @throws std::bad_alloc when a container or string grows.
    [[nodiscard]] std::vector<float>
    read_tensor_float(const gguf_tensor &tensor) const;

    static std::optional<ggml_type_info> tensor_type_info(std::uint32_t type);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_H
