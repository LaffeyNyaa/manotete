#include "manotete/engine/online/base64.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

#include <cpp-base64/base64.h>

namespace manotete::engine::online {
std::string base64_encode(std::string_view bytes) {
    return ::base64_encode(bytes, false);
}

bool base64::decode(std::string_view text, std::string &out_bytes) {
    out_bytes.clear();

    std::string filtered;
    filtered.reserve(text.size());

    for (const char character : text) {
        if (character == '\r' || character == '\n' || character == ' ') {
            continue;
        }

        if (character == '=') {
            break;
        }

        // cpp-base64 accepts URL-safe '-' and '_', which this interface
        // rejects.
        const bool valid = (character >= 'A' && character <= 'Z') ||
                           (character >= 'a' && character <= 'z') ||
                           (character >= '0' && character <= '9') ||
                           character == '+' || character == '/';

        if (!valid) {
            return false;
        }

        filtered.push_back(character);
    }

    // cpp-base64 decodes in 4-character groups; a lone trailing character has
    // no complete byte, which the original bitstream discards as well.
    if (filtered.size() % 4 == 1) {
        filtered.pop_back();
    }

    try {
        out_bytes = ::base64_decode(filtered, false);
    } catch (const std::runtime_error &) {
        out_bytes.clear();
        return false;
    }

    return true;
}
} // namespace manotete::engine::online
