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

/** Hashes a file; throws std::runtime_error when the file cannot be read. */
sha256_digest sha256_file(const std::string &path);

/** Lowercase hexadecimal encoding. */
std::string sha256_hex(const sha256_digest &hash);

/** Decodes a 64-character hex string; nullopt when malformed. */
std::optional<sha256_digest> sha256_from_hex(std::string_view hex);
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_SHA256_H
