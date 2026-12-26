#include "manotete/engine/core/sha256.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <picosha2.h>

#include "manotete/engine/core/io_stream_closer.h"

namespace manotete::engine::core {
namespace {
int hex_value(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }

    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }

    if (character >= 'A' && character <= 'F') {
        return character - 'A' + 10;
    }

    return -1;
}
} // namespace

sha256_digest sha256(const void *data, std::size_t size) {
    const std::span<const std::uint8_t> bytes(
        static_cast<const std::uint8_t *>(data), size);

    sha256_digest out{};
    picosha2::hash256(bytes.begin(), bytes.end(), out.begin(), out.end());
    return out;
}

sha256_digest sha256::sha256_file(const std::string &path) {
    std::unique_ptr<SDL_IOStream, detail::io_stream_closer> stream(
        SDL_IOFromFile(path.c_str(), "rb"));

    if (!stream) {
        throw std::runtime_error("failed to open " + path + ": " +
                                 SDL_GetError());
    }

    picosha2::hash256_one_by_one hasher;

    std::array<std::uint8_t, std::size_t{64} * 1024> buffer{};
    bool eof = false;

    for (;;) {
        const std::size_t read =
            SDL_ReadIO(stream.get(), buffer.data(), sizeof(buffer));

        if (read == 0) {
            eof = SDL_GetIOStatus(stream.get()) == SDL_IO_STATUS_EOF;
            break;
        }

        hasher.process(buffer.begin(),
                       buffer.begin() + static_cast<std::ptrdiff_t>(read));
    }

    if (!eof) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    hasher.finish();

    sha256_digest out{};
    hasher.get_hash_bytes(out.begin(), out.end());
    return out;
}

std::string sha256_hex(const sha256_digest &hash) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(hash.size() * 2);

    for (std::uint8_t byte : hash) {
        const std::uint32_t value = byte;
        out.push_back(digits.at(value >> 4U));
        out.push_back(digits.at(value & 0x0fU));
    }

    return out;
}

std::optional<sha256_digest> sha256_from_hex(std::string_view hex) {
    if (hex.size() < 64) {
        return std::nullopt;
    }

    sha256_digest out{};

    for (std::size_t index = 0; index < out.size(); ++index) {
        const int high = hex_value(hex.at(index * 2));
        const int low = hex_value(hex.at((index * 2) + 1));

        if (high < 0 || low < 0) {
            return std::nullopt;
        }

        const std::uint32_t byte = (static_cast<std::uint32_t>(high) << 4U) |
                                   static_cast<std::uint32_t>(low);

        out.at(index) = static_cast<std::uint8_t>(byte);
    }

    return out;
}
} // namespace manotete::engine::core
