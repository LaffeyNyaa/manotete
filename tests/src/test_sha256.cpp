#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "manotete/engine/core/sha256.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

using manotete::engine::core::sha256;
using manotete::engine::core::sha256_digest;
using manotete::engine::core::sha256_file;
using manotete::engine::core::sha256_from_hex;
using manotete::engine::core::sha256_hex;

struct hash_vector {
    std::string_view text;
    std::string_view hex;
};

constexpr hash_vector fips_vectors[] = {
    {"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b"
         "855"},

    {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f2"
            "0015ad"},

    {"abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoi"
     "jklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu",
     "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1"},

    {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
     "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
};

} // namespace

TEST_CASE("sha256 digests match FIPS 180-2 test vectors", "[sha256]") {
    for (const hash_vector &vector : fips_vectors) {
        REQUIRE(sha256_hex(sha256(vector.text.data(), vector.text.size())) ==
                vector.hex);
    }

    const std::string million_a(1000000, 'a');

    REQUIRE(sha256_hex(sha256(million_a.data(), million_a.size())) ==
            "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112c"
            "d0");
}

TEST_CASE("sha256_from_hex decodes and rejects malformed input", "[sha256]") {
    const sha256_digest digest = sha256("abc", 3);
    const std::string hex = sha256_hex(digest);

    const std::optional<sha256_digest> decoded = sha256_from_hex(hex);
    REQUIRE(decoded.has_value());
    REQUIRE(*decoded == digest);

    std::string upper = hex;

    std::transform(
        upper.begin(), upper.end(), upper.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    const std::optional<sha256_digest> upper_decoded = sha256_from_hex(upper);
    REQUIRE(upper_decoded.has_value());
    REQUIRE(*upper_decoded == digest);

    REQUIRE_FALSE(sha256_from_hex(hex.substr(0, 63)).has_value());
    REQUIRE_FALSE(sha256_from_hex("").has_value());

    std::string malformed = hex;
    malformed[0] = 'g';
    REQUIRE_FALSE(sha256_from_hex(malformed).has_value());

    malformed = hex;
    malformed[31] = ' ';
    REQUIRE_FALSE(sha256_from_hex(malformed).has_value());
}

TEST_CASE("sha256_file hashes file contents", "[sha256]") {
    const manotete::tests::temp_dir temp;
    const std::string path = temp.path() + "/sample.bin";

    {
        std::ofstream stream(path, std::ios::binary);
        stream << "abc";
    }

    REQUIRE(sha256_file(path) == sha256("abc", 3));

    const std::string text(200000, 'x');

    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << text;
    }

    REQUIRE(sha256_file(path) == sha256(text.data(), text.size()));

    REQUIRE_THROWS_MATCHES(sha256_file(temp.path() + "/missing.bin"),
                           std::runtime_error,
                           Catch::Matchers::MessageMatches(
                               Catch::Matchers::StartsWith("failed to open")));
}
