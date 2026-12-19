#include "manotete/engine/online/base64.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::engine::online {
namespace {
constexpr std::string_view alphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int decode_value(char character) {
    if (character >= 'A' && character <= 'Z') {
        return character - 'A';
    }

    if (character >= 'a' && character <= 'z') {
        return character - 'a' + 26;
    }

    if (character >= '0' && character <= '9') {
        return character - '0' + 52;
    }

    if (character == '+') {
        return 62;
    }

    if (character == '/') {
        return 63;
    }

    return -1;
}
} // namespace

std::string base64_encode(std::string_view bytes) {
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);

    std::size_t offset = 0;

    while (offset + 3 <= bytes.size()) {
        const std::uint32_t group =
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes.at(offset)))
                << 16U |
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes.at(offset + 1)))
                << 8U |
            static_cast<std::uint8_t>(bytes.at(offset + 2));

        out.push_back(alphabet.at((group >> 18U) & 0x3fU));
        out.push_back(alphabet.at((group >> 12U) & 0x3fU));
        out.push_back(alphabet.at((group >> 6U) & 0x3fU));
        out.push_back(alphabet.at(group & 0x3fU));
        offset += 3;
    }

    const std::size_t remaining = bytes.size() - offset;

    if (remaining == 1) {
        const std::uint32_t group =
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes.at(offset)))
            << 16U;

        out.push_back(alphabet.at((group >> 18U) & 0x3fU));
        out.push_back(alphabet.at((group >> 12U) & 0x3fU));
        out.push_back('=');
        out.push_back('=');
    } else if (remaining == 2) {
        const std::uint32_t group =
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes.at(offset)))
                << 16U |
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(bytes.at(offset + 1)))
                << 8U;

        out.push_back(alphabet.at((group >> 18U) & 0x3fU));
        out.push_back(alphabet.at((group >> 12U) & 0x3fU));
        out.push_back(alphabet.at((group >> 6U) & 0x3fU));
        out.push_back('=');
    }

    return out;
}

bool base64_decode(std::string_view text, std::string &out_bytes) {
    out_bytes.clear();

    std::uint32_t group = 0;
    std::uint32_t bits = 0;

    for (const char character : text) {
        if (character == '\r' || character == '\n' || character == ' ') {
            continue;
        }

        if (character == '=') {
            break;
        }

        const int value = decode_value(character);

        if (value < 0) {
            out_bytes.clear();
            return false;
        }

        group = (group << 6U) | static_cast<std::uint32_t>(value);
        bits += 6;

        if (bits >= 8) {
            bits -= 8;
            out_bytes.push_back(static_cast<char>((group >> bits) & 0xffU));
        }
    }

    return true;
}
} // namespace manotete::engine::online
