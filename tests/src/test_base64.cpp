#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/base64.h"

namespace {
using manotete::engine::online::base64_decode;
using manotete::engine::online::base64_encode;

constexpr std::array rfc4648_vectors =
    std::to_array<std::pair<std::string_view, std::string_view>>({
        {"", ""},
        {"f", "Zg=="},
        {"fo", "Zm8="},
        {"foo", "Zm9v"},
        {"foob", "Zm9vYg=="},
        {"fooba", "Zm9vYmE="},
        {"foobar", "Zm9vYmFy"},
    });
} // namespace

TEST_CASE("base64 round trips and rejects malformed input", "[base64]") {
    for (const auto &[plain, encoded] : rfc4648_vectors) {
        REQUIRE(base64_encode(plain) == encoded);

        std::string bytes;
        REQUIRE(base64_decode(encoded, bytes));
        REQUIRE(bytes == plain);
    }

    SECTION("binary payloads survive a round trip") {
        std::string plain;

        for (std::size_t index = 0; index < 600; ++index) {
            plain.push_back(static_cast<char>((index * 37) + (index / 251)));
        }

        std::string bytes;
        REQUIRE(base64_decode(base64_encode(plain), bytes));
        REQUIRE(bytes == plain);
    }

    SECTION("whitespace is tolerated and other bytes are rejected") {
        std::string bytes;
        REQUIRE(base64_decode("Zm 9v\nYm\rFy", bytes));
        REQUIRE(bytes == "foobar");
        REQUIRE(base64_decode("Zg=\r\n=", bytes));
        REQUIRE(bytes == "f");
        REQUIRE_FALSE(base64_decode("Zm9*", bytes));
        REQUIRE_FALSE(base64_decode("Zm9@v", bytes));
        REQUIRE_FALSE(base64_decode("Zm9v!", bytes));
    }
}
