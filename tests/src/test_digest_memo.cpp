#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/digest_memo.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace file = manotete::engine::platform::file;

using manotete::engine::core::digest_memo;
using manotete::engine::core::digest_memo_decode;
using manotete::engine::core::digest_memo_encode;
using manotete::engine::core::digest_memo_entry;
using manotete::engine::core::digest_memo_file_name;
using manotete::engine::core::sha256;
using manotete::engine::core::sha256_digest;

sha256_digest digest_of(std::string_view text) {
    return sha256(text.data(), text.size());
}

digest_memo_entry entry_of(std::string_view text) {
    digest_memo_entry entry;
    entry.size = text.size();
    entry.modified = 1234567890;
    entry.digest = digest_of(text);
    return entry;
}
} // namespace

TEST_CASE("digest memos survive their own file format", "[digest_memo]") {
    SECTION("an entry round trips through encode and decode") {
        const auto source = entry_of("the model");
        const auto bytes = digest_memo_encode(source);
        const auto parsed = digest_memo_decode(bytes.data(), bytes.size());
        REQUIRE(parsed.has_value());

        // A real branch is what the tidy guard analysis understands; a Catch
        // assertion macro alone never proves the optional filled.
        if (parsed) {
            REQUIRE(parsed->size == source.size);
            REQUIRE(parsed->digest == source.digest);
        }
    }

    SECTION("decoding rejects data it did not write") {
        const auto bytes = digest_memo_encode(entry_of("a"));
        REQUIRE_FALSE(digest_memo_decode(nullptr, 0).has_value());

        REQUIRE_FALSE(
            digest_memo_decode(bytes.data(), bytes.size() - 1).has_value());

        auto damaged = bytes;
        damaged.at(0) = static_cast<std::uint8_t>(damaged.at(0) ^ 0xFFU);

        REQUIRE_FALSE(
            digest_memo_decode(damaged.data(), damaged.size()).has_value());
    }

    SECTION("a memo is trusted only while the model is untouched") {
        const manotete::tests::temp_dir temp;

        const auto directory =
            file::join({.directory = temp.path(), .name = "digests"});

        const auto model =
            file::join({.directory = temp.path(), .name = "model.gguf"});

        REQUIRE(file::file_io::write(model, "first content", 13));

        const auto memo_path = file::join(
            {.directory = directory, .name = digest_memo_file_name(model)});

        {
            digest_memo memo(directory);
            REQUIRE(memo.digest(model) == digest_of("first content"));
            REQUIRE(file::file_io::exists(memo_path));
        }

        auto trusted = entry_of("remembered");
        trusted.size = file::file_io::size(model).value_or(0);
        trusted.modified = file::file_io::modified(model).value_or(0);
        const auto encoded = digest_memo_encode(trusted);

        REQUIRE(
            file::file_io::write(memo_path, encoded.data(), encoded.size()));

        digest_memo reloaded(directory);
        REQUIRE(reloaded.digest(model) == digest_of("remembered"));

        const std::string_view longer = "a much longer content";
        REQUIRE(file::file_io::write(model, longer.data(), longer.size()));
        digest_memo resized(directory);
        REQUIRE(resized.digest(model) == digest_of("a much longer content"));

        const std::string_view junk = "not a digest memo";
        REQUIRE(file::file_io::write(memo_path, junk.data(), junk.size()));
        digest_memo repaired(directory);
        REQUIRE(repaired.digest(model) == digest_of("a much longer content"));

        const auto rewritten = file::file_io::read(memo_path);

        REQUIRE(
            digest_memo_decode(rewritten.data(), rewritten.size()).has_value());
    }
}
