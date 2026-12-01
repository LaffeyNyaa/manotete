#include "mano/engine/core/sha256.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <fstream>
#include <stdexcept>
#include <string>

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::core::sha256;
using mano::engine::core::sha256_digest;
using mano::engine::core::sha256_file;
using mano::engine::core::sha256_from_hex;
using mano::engine::core::sha256_hex;

constexpr std::size_t digest_size = 32;

std::string read_all(const std::string &path) {
    std::ifstream stream(path, std::ios::binary);

    return std::string(std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>());
}

} // namespace

TEST_CASE("sha256 digests match FIPS 180-2 test vectors", "[sha256]") {
    SECTION("empty message") {
        const sha256_digest digest = sha256("", 0);

        REQUIRE(sha256_hex(digest) ==
                "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b"
                "855");
    }

    SECTION("short message") {
        const std::string text = "abc";
        const sha256_digest digest = sha256(text.data(), text.size());

        REQUIRE(sha256_hex(digest) ==
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015"
                "ad");
    }

    SECTION("two block message") {
        const std::string text =
            "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoi"
            "jklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";

        const sha256_digest digest = sha256(text.data(), text.size());

        REQUIRE(sha256_hex(digest) ==
                "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9"
                "d1");
    }

    SECTION("message crossing one block boundary") {
        const std::string text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmn"
                                 "lmnomnopnopq";

        REQUIRE(text.size() == 56);
        const sha256_digest digest = sha256(text.data(), text.size());

        REQUIRE(sha256_hex(digest) ==
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06"
                "c1");
    }

    SECTION("one million a characters") {
        const std::string text(1000000, 'a');
        const sha256_digest digest = sha256(text.data(), text.size());

        REQUIRE(sha256_hex(digest) ==
                "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112c"
                "d0");
    }
}

TEST_CASE("sha256_hex produces lowercase hexadecimal", "[sha256]") {
    const sha256_digest digest = sha256("abc", 3);
    const std::string hex = sha256_hex(digest);
    REQUIRE(hex.size() == digest_size * 2);

    for (const char character : hex) {
        REQUIRE((character == '0' || character == '1' || character == '2' ||
                 character == '3' || character == '4' || character == '5' ||
                 character == '6' || character == '7' || character == '8' ||
                 character == '9' || (character >= 'a' && character <= 'f')));
    }
}

TEST_CASE("sha256_from_hex decodes and rejects malformed input", "[sha256]") {
    const sha256_digest digest = sha256("abc", 3);
    const std::string hex = sha256_hex(digest);

    SECTION("roundtrip") {
        const std::optional<sha256_digest> decoded = sha256_from_hex(hex);
        REQUIRE(decoded.has_value());
        REQUIRE(*decoded == digest);
    }

    SECTION("uppercase letters are accepted") {
        std::string upper;

        for (const char character : hex) {
            upper.push_back(static_cast<char>(
                character >= 'a' && character <= 'f' ? character - 'a' + 'A'
                                                     : character));
        }

        const std::optional<sha256_digest> decoded = sha256_from_hex(upper);
        REQUIRE(decoded.has_value());
        REQUIRE(*decoded == digest);
    }

    SECTION("too short is rejected") {
        REQUIRE_FALSE(sha256_from_hex(hex.substr(0, 63)).has_value());
        REQUIRE_FALSE(sha256_from_hex("").has_value());
    }

    SECTION("invalid characters are rejected") {
        std::string malformed = hex;
        malformed[0] = 'g';
        REQUIRE_FALSE(sha256_from_hex(malformed).has_value());

        malformed = hex;
        malformed[31] = ' ';
        REQUIRE_FALSE(sha256_from_hex(malformed).has_value());
    }
}

TEST_CASE("sha256_file hashes file contents", "[sha256]") {
    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = directory + "/sample.bin";

    {
        std::ofstream stream(path, std::ios::binary);
        stream << "abc";
    }

    SECTION("matches in memory hash") {
        REQUIRE(sha256_file(path) == sha256("abc", 3));
    }

    SECTION("large file is hashed in chunks") {
        const std::string text(200000, 'x');

        {
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            stream << text;
        }

        REQUIRE(read_all(path) == text);
        REQUIRE(sha256_file(path) == sha256(text.data(), text.size()));
    }

    SECTION("missing file throws") {
        REQUIRE_THROWS_MATCHES(sha256_file(directory + "/missing.bin"),
                               std::runtime_error,
                               Catch::Matchers::MessageMatches(
                                   Catch::Matchers::StartsWith("failed to "
                                                               "open")));
    }

    mano::tests::remove_temp_dir(directory);
}
