#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <ios>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::core::sha256;
using manotete::engine::core::sha256_from_hex;
using manotete::engine::core::sha256_hex;

constexpr std::array fips_vectors =
    std::to_array<std::pair<std::string_view, std::string_view>>({
        {
            "",
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b"
            "855",
        },
        {
            "abc",
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f2"
            "0015ad",
        },
        {
            "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoi"
            "jklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu",
            "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1",
        },
        {
            "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        },
    });
} // namespace

TEST_CASE("sha256 matches FIPS 180-2 and keeps its hex format", "[sha256]") {
    SECTION("the FIPS 180-2 vectors hash exactly") {
        for (const auto &[text, hex] : fips_vectors) {
            REQUIRE(sha256_hex(sha256(text.data(), text.size())) == hex);
        }

        const std::string million_a(1000000, 'a');

        REQUIRE(sha256_hex(sha256(million_a.data(), million_a.size())) ==
                "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc71"
                "12cd0");
    }

    SECTION("a hex digest decodes in either case and rejects malformed text") {
        const auto digest = sha256("abc", 3);
        const auto hex = sha256_hex(digest);
        REQUIRE(sha256_from_hex(hex) == digest);

        auto upper = hex;

        std::ranges::transform(upper, upper.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });

        REQUIRE(sha256_from_hex(upper) == digest);

        REQUIRE_FALSE(sha256_from_hex(hex.substr(0, 63)).has_value());

        auto malformed = hex;
        malformed.at(0) = 'g';
        REQUIRE_FALSE(sha256_from_hex(malformed).has_value());
    }

    SECTION("sha256_file hashes whole files and throws when unreadable") {
        const manotete::tests::temp_dir temp;
        const auto path = temp.path() + "/sample.bin";

        {
            std::ofstream stream(
                manotete::engine::platform::file::file_io::native_path(path),
                std::ios::binary);

            stream << "abc";
        }

        REQUIRE(sha256::sha256_file(path) == sha256("abc", 3));

        const std::string text(200000, 'x');

        {
            std::ofstream stream(
                manotete::engine::platform::file::file_io::native_path(path),
                static_cast<std::ios::openmode>(
                    static_cast<unsigned>(std::ios::binary) |
                    static_cast<unsigned>(std::ios::trunc)));

            stream << text;
        }

        REQUIRE(sha256::sha256_file(path) == sha256(text.data(), text.size()));

        REQUIRE_THROWS_MATCHES(
            sha256::sha256_file(temp.path() + "/missing.bin"),
            std::runtime_error,
            Catch::Matchers::MessageMatches(
                Catch::Matchers::StartsWith("failed to open")));
    }
}
