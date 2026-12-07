#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/online/base64.h"

namespace {

using mano::engine::online::base64_decode;
using mano::engine::online::base64_encode;

struct base64_vector {
    std::string_view plain;
    std::string_view encoded;
};

constexpr base64_vector rfc4648_vectors[] = {
    {"", ""},
    {"f", "Zg=="},
    {"fo", "Zm8="},
    {"foo", "Zm9v"},
    {"foob", "Zm9vYg=="},
    {"fooba", "Zm9vYmE="},
    {"foobar", "Zm9vYmFy"},
};

} // namespace

TEST_CASE("base64_encode matches RFC 4648 test vectors", "[base64]") {
    for (const base64_vector &vector : rfc4648_vectors) {
        CAPTURE(vector.plain, vector.encoded);
        REQUIRE(base64_encode(vector.plain) == vector.encoded);
    }
}

TEST_CASE("base64_decode matches RFC 4648 test vectors", "[base64]") {
    for (const base64_vector &vector : rfc4648_vectors) {
        CAPTURE(vector.plain, vector.encoded);

        std::string bytes;
        REQUIRE(base64_decode(vector.encoded, bytes));
        REQUIRE(bytes == vector.plain);
    }
}

TEST_CASE("base64 round trips binary data of every size", "[base64]") {
    std::string plain;

    for (std::size_t index = 0; index < 600; ++index) {
        plain.push_back(static_cast<char>(index * 37 + index / 251));
    }

    for (std::size_t size = 0; size <= plain.size(); ++size) {
        const std::string encoded =
            base64_encode(std::string_view(plain).substr(0, size));

        std::string bytes;
        REQUIRE(base64_decode(encoded, bytes));
        REQUIRE(bytes == plain.substr(0, size));
    }
}

TEST_CASE("base64_decode tolerates line breaks and spaces", "[base64]") {
    std::string bytes;

    REQUIRE(base64_decode("Zm9v\r\nYmFy", bytes));
    REQUIRE(bytes == "foobar");

    REQUIRE(base64_decode("Zm 9v\nYm\rFy", bytes));
    REQUIRE(bytes == "foobar");

    REQUIRE(base64_decode("Zg=\r\n=", bytes));
    REQUIRE(bytes == "f");
}

TEST_CASE("base64_decode rejects invalid characters", "[base64]") {
    std::string bytes;

    REQUIRE_FALSE(base64_decode("Zm9*", bytes));
    REQUIRE_FALSE(base64_decode("Z@9v", bytes));
    REQUIRE_FALSE(base64_decode("Zm9-", bytes));
    REQUIRE_FALSE(base64_decode("Zm9v!", bytes));
}
