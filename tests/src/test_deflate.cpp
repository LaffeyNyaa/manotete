#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive.h"

namespace {
namespace archive = manotete::engine::platform::archive;

using manotete::engine::core::const_byte_span;

const_byte_span bytes_of(const std::string &text) {
    return std::as_bytes(std::span{text});
}

const_byte_span bytes_of(const std::vector<std::uint8_t> &data) {
    return std::as_bytes(std::span{data});
}

std::string text_of(const std::vector<std::uint8_t> &data) {
    return std::string{data.begin(), data.end()};
}
} // namespace

TEST_CASE("platform archive raw deflate round trip", "[platform]") {
    SECTION("deflated bytes inflate back to the exact payload") {
        std::string payload;

        for (int round = 0; round < 900; ++round) {
            payload += "The quick brown fox packs 26 glyphs.\n";
        }

        std::vector<std::uint8_t> compressed;

        REQUIRE(
            archive::archive_io::raw_deflate(bytes_of(payload), compressed));

        std::vector<std::uint8_t> restored;

        REQUIRE(archive::archive_io::raw_inflate(bytes_of(compressed),
                                                 payload.size(), restored));

        REQUIRE(text_of(restored) == payload);
    }

    SECTION("empty input round-trips as empty output") {
        const std::string empty;

        std::vector<std::uint8_t> compressed;
        REQUIRE(archive::archive_io::raw_deflate(bytes_of(empty), compressed));

        std::vector<std::uint8_t> restored{1U, 2U, 3U};

        REQUIRE(archive::archive_io::raw_inflate(bytes_of(compressed), 0,
                                                 restored));

        REQUIRE(restored.empty());

        std::vector<std::uint8_t> bare;
        REQUIRE(archive::archive_io::raw_inflate(const_byte_span{}, 0, bare));
        REQUIRE(bare.empty());

        REQUIRE_FALSE(
            archive::archive_io::raw_inflate(const_byte_span{}, 1, bare));
    }

    SECTION("an inflate that cannot answer the promised size is refused") {
        const std::string payload = "measure twice, cut once";

        std::vector<std::uint8_t> compressed;

        REQUIRE(
            archive::archive_io::raw_deflate(bytes_of(payload), compressed));

        std::vector<std::uint8_t> restored;

        REQUIRE_FALSE(archive::archive_io::raw_inflate(
            bytes_of(compressed), payload.size() + 1, restored));

        REQUIRE_FALSE(archive::archive_io::raw_inflate(
            bytes_of(compressed), payload.size() - 1, restored));
    }

    SECTION("a truncated stream is refused before it is trusted") {
        std::string payload;

        for (int round = 0; round < 4000; ++round) {
            payload += "Compression needs a stream long enough to chop. ";
        }

        std::vector<std::uint8_t> compressed;

        REQUIRE(
            archive::archive_io::raw_deflate(bytes_of(payload), compressed));

        compressed.resize(compressed.size() / 2);

        std::vector<std::uint8_t> restored;

        REQUIRE_FALSE(archive::archive_io::raw_inflate(
            bytes_of(compressed), payload.size(), restored));
    }
}
