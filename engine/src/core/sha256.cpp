#include "manotete/engine/core/sha256.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

namespace manotete::engine::core {
namespace {
struct sha256_state {
    std::array<std::uint32_t, 8> state;
    std::uint64_t bit_count;
    std::array<std::uint8_t, 64> buffer;
    std::size_t buffer_size;
};

constexpr std::array<std::uint32_t, 64> constants = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU,
    0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U,
    0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U,
    0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U,
    0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
    0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U,
    0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U, 0x1e376c08U,
    0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU,
    0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

constexpr std::array<std::uint32_t, 8> initial = {
    0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
    0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
};

std::uint32_t rotr(std::uint32_t value, unsigned count) {
    return (value >> count) | (value << (32U - count));
}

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

struct sha256_helpers {
    static void transform(sha256_state &state,
                          std::span<const std::uint8_t> block) {
        std::array<std::uint32_t, 64> words{};

        for (std::size_t index = 0; index < 16; ++index) {
            std::uint32_t word = 0;

            for (const std::uint8_t byte : block.subspan(index * 4, 4)) {
                word = (word << 8U) | byte;
            }

            words.at(index) = word;
        }

        for (std::size_t index = 16; index < 64; ++index) {
            const std::uint32_t s0 = rotr(words.at(index - 15), 7) ^
                                     rotr(words.at(index - 15), 18) ^
                                     (words.at(index - 15) >> 3U);

            const std::uint32_t s1 = rotr(words.at(index - 2), 17) ^
                                     rotr(words.at(index - 2), 19) ^
                                     (words.at(index - 2) >> 10U);

            words.at(index) =
                words.at(index - 16) + s0 + words.at(index - 7) + s1;
        }

        std::uint32_t a = state.state.at(0);
        std::uint32_t b = state.state.at(1);
        std::uint32_t c = state.state.at(2);
        std::uint32_t d = state.state.at(3);
        std::uint32_t e = state.state.at(4);
        std::uint32_t f = state.state.at(5);
        std::uint32_t g = state.state.at(6);
        std::uint32_t h = state.state.at(7);

        for (int index = 0; index < 64; ++index) {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t choose = (e & f) ^ (~e & g);

            const std::uint32_t temp1 =
                h + s1 + choose + constants.at(index) + words.at(index);

            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = s0 + majority;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state.state.at(0) += a;
        state.state.at(1) += b;
        state.state.at(2) += c;
        state.state.at(3) += d;
        state.state.at(4) += e;
        state.state.at(5) += f;
        state.state.at(6) += g;
        state.state.at(7) += h;
    }

    static void init(sha256_state &state) {
        state.state = initial;
        state.bit_count = 0;
        state.buffer_size = 0;
    }

    static void update(sha256_state &state,
                       std::span<const std::uint8_t> data) {
        state.bit_count += static_cast<std::uint64_t>(data.size()) * 8U;

        while (!data.empty()) {
            const std::size_t free_space =
                state.buffer.size() - state.buffer_size;

            const std::size_t chunk =
                data.size() < free_space ? data.size() : free_space;

            std::ranges::copy(data.first(chunk),
                              std::span<std::uint8_t>(state.buffer)
                                  .subspan(state.buffer_size)
                                  .begin());

            state.buffer_size += chunk;
            data = data.subspan(chunk);

            if (state.buffer_size == state.buffer.size()) {
                transform(state, state.buffer);
                state.buffer_size = 0;
            }
        }
    }

    static void final(sha256_state &state, sha256_digest &out) {
        const std::uint64_t bit_count = state.bit_count;

        constexpr std::uint8_t padding = 0x80;
        update(state, std::span<const std::uint8_t>(&padding, 1));

        constexpr std::uint8_t zero = 0;

        while (state.buffer_size != 56) {
            update(state, std::span<const std::uint8_t>(&zero, 1));
        }

        std::array<std::uint8_t, 8> length_bytes{};

        for (std::size_t index = 0; index < 8; ++index) {
            length_bytes.at(index) =
                static_cast<std::uint8_t>(bit_count >> (56U - (index * 8U)));
        }

        update(state, length_bytes);

        for (std::size_t index = 0; index < 8; ++index) {
            out.at(index * 4) =
                static_cast<std::uint8_t>(state.state.at(index) >> 24U);

            out.at((index * 4) + 1) =
                static_cast<std::uint8_t>(state.state.at(index) >> 16U);

            out.at((index * 4) + 2) =
                static_cast<std::uint8_t>(state.state.at(index) >> 8U);

            out.at((index * 4) + 3) =
                static_cast<std::uint8_t>(state.state.at(index));
        }
    }
};
} // namespace

sha256_digest sha256(const void *data, std::size_t size) {
    sha256_state state{};
    sha256_helpers::init(state);

    sha256_helpers::update(
        state, std::span(static_cast<const std::uint8_t *>(data), size));

    sha256_digest out{};
    sha256_helpers::final(state, out);
    return out;
}

namespace {
struct io_stream_closer {
    void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
};
} // namespace

sha256_digest sha256::sha256_file(const std::string &path) {
    std::unique_ptr<SDL_IOStream, io_stream_closer> stream(
        SDL_IOFromFile(path.c_str(), "rb"));

    if (!stream) {
        throw std::runtime_error("failed to open " + path + ": " +
                                 SDL_GetError());
    }

    sha256_state state{};
    sha256_helpers::init(state);

    std::array<std::uint8_t, std::size_t{64} * 1024> buffer{};
    bool eof = false;

    for (;;) {
        const std::size_t read =
            SDL_ReadIO(stream.get(), buffer.data(), sizeof(buffer));

        if (read == 0) {
            eof = SDL_GetIOStatus(stream.get()) == SDL_IO_STATUS_EOF;
            break;
        }

        sha256_helpers::update(
            state, std::span<const std::uint8_t>(buffer.data(), read));
    }

    if (!eof) {
        throw std::runtime_error("failed to read " + path + ": " +
                                 SDL_GetError());
    }

    sha256_digest out{};
    sha256_helpers::final(state, out);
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
