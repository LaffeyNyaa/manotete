#ifndef MANOTETE_ENGINE_ONLINE_BASE64_H
#define MANOTETE_ENGINE_ONLINE_BASE64_H

#include <string>
#include <string_view>

namespace manotete::engine::online {
/** Encodes bytes into the base64 alphabet with padding and no line breaks. */
std::string base64_encode(std::string_view bytes);

/** Decodes base64 text, tolerating line breaks and spaces; false when the text
    holds any other invalid character. */
bool base64_decode(std::string_view text, std::string &out_bytes);
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_BASE64_H
