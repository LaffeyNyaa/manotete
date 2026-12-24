#ifndef MANOTETE_ENGINE_CORE_SHA256_H
#define MANOTETE_ENGINE_CORE_SHA256_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace manotete::engine::core {
using sha256_digest = std::array<std::uint8_t, 32>;

sha256_digest sha256(const void *data, std::size_t size);

/// Lowercase hexadecimal encoding of a digest.
/// @return The 64-character lowercase hex string.
/// @throws std::bad_alloc when a container or string grows.
std::string sha256_hex(const sha256_digest &hash);

/// @return The decoded digest, or nullopt if the first 64 characters are not
/// valid hex digits. Extra trailing characters are ignored.
std::optional<sha256_digest> sha256_from_hex(std::string_view hex);

class sha256 {
  public:
    /// @throws std::runtime_error when the file cannot be opened or read.
    static sha256_digest sha256_file(const std::string &path);
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_SHA256_H
