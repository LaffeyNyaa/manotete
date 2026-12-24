#ifndef MANOTETE_ENGINE_ONLINE_BASE64_H
#define MANOTETE_ENGINE_ONLINE_BASE64_H

#include <string>
#include <string_view>

namespace manotete::engine::online {
/// Encodes bytes into the base64 alphabet with padding and no line breaks.
std::string base64_encode(std::string_view bytes);

/// Base64 codec shared by every provider's binary response path.
class base64 {
  public:
    /// Decodes base64 text, tolerating line breaks and spaces; false when the
    /// text holds any other invalid character.
    /// @return True when all non-whitespace characters were valid base64.
    /// @throws std::bad_alloc when a container or string grows.
    static bool decode(std::string_view text, std::string &out_bytes);
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_BASE64_H
