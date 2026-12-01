#include "mano/engine/core/digest_memo.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "mano/engine/platform/file.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::core::digest_memo;
using mano::engine::core::digest_memo_decode;
using mano::engine::core::digest_memo_encode;
using mano::engine::core::digest_memo_entry;
using mano::engine::core::digest_memo_file_name;
using mano::engine::core::sha256;
using mano::engine::core::sha256_digest;
using mano::engine::core::sha256_hex;
using mano::engine::platform::file::exists;
using mano::engine::platform::file::join;
using mano::engine::platform::file::modified;
using mano::engine::platform::file::read;
using mano::engine::platform::file::size;
using mano::engine::platform::file::write;

digest_memo_entry entry_of(const char *text) {
    digest_memo_entry entry;
    entry.size = 4096;
    entry.modified = 1234567890;
    entry.digest = sha256(text, std::strlen(text));
    return entry;
}

sha256_digest digest_of(const char *text) {
    return sha256(text, std::strlen(text));
}

std::string make_model(const std::string &directory, const std::string &name,
                       const std::string &contents) {
    const std::string path = join(directory, name);
    REQUIRE(write(path, contents.data(), contents.size()));
    return path;
}

} // namespace

TEST_CASE("digest memos survive their own file format", "[digest_memo]") {
    const digest_memo_entry source = entry_of("the model");

    const std::vector<std::uint8_t> bytes = digest_memo_encode(source);

    const std::optional<digest_memo_entry> parsed =
        digest_memo_decode(bytes.data(), bytes.size());

    REQUIRE(parsed.has_value());
    REQUIRE(parsed->size == source.size);
    REQUIRE(parsed->modified == source.modified);
    REQUIRE(parsed->digest == source.digest);
}

TEST_CASE("digest decoding rejects data it did not write", "[digest_memo]") {
    const std::vector<std::uint8_t> bytes = digest_memo_encode(entry_of("a"));

    SECTION("empty input") {
        REQUIRE_FALSE(digest_memo_decode(nullptr, 0).has_value());
    }

    SECTION("truncated input") {
        REQUIRE_FALSE(
            digest_memo_decode(bytes.data(), bytes.size() - 1).has_value());
    }

    SECTION("trailing garbage") {
        std::vector<std::uint8_t> longer = bytes;
        longer.push_back(0);

        REQUIRE_FALSE(
            digest_memo_decode(longer.data(), longer.size()).has_value());
    }

    SECTION("broken signature") {
        std::vector<std::uint8_t> damaged = bytes;
        damaged[0] = static_cast<std::uint8_t>(damaged[0] ^ 0xFFU);

        REQUIRE_FALSE(
            digest_memo_decode(damaged.data(), damaged.size()).has_value());
    }
}

TEST_CASE("digest memo files follow the path they stand for", "[digest_memo]") {
    REQUIRE(digest_memo_file_name(
                "/models/mmproj-Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf") !=
            digest_memo_file_name(
                "/other/mmproj-Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf"));

    REQUIRE(digest_memo_file_name("x").size() == 64 + 4);
}

TEST_CASE("digest memo trusts its file only while the model is untouched",
          "[digest_memo]") {
    const std::string root = mano::tests::make_temp_dir();
    const std::string directory = join(root, "digests");

    const std::string model = make_model(root, "model.gguf", "first content");

    const std::string memo_path = join(directory, digest_memo_file_name(model));

    {
        digest_memo memo(directory);

        REQUIRE(memo.digest(model) == digest_of("first content"));
        REQUIRE(exists(memo_path));
    }

    digest_memo_entry trusted;
    trusted.size = size(model).value_or(0);
    trusted.modified = modified(model).value_or(0);

    SECTION("a remembered digest is read instead of hashing the file again") {
        trusted.digest = digest_of("remembered");

        REQUIRE(write(memo_path, digest_memo_encode(trusted).data(),
                      digest_memo_encode(trusted).size()));

        digest_memo reloaded(directory);

        REQUIRE(sha256_hex(reloaded.digest(model)) ==
                sha256_hex(digest_of("remembered")));
    }

    SECTION("a model that changed size is hashed again") {
        make_model(root, "model.gguf", "a much longer content");

        digest_memo reloaded(directory);

        REQUIRE(reloaded.digest(model) == digest_of("a much longer content"));
    }

    SECTION("a memo that is not a memo is replaced") {
        const std::string junk = "not a digest memo";
        REQUIRE(write(memo_path, junk.data(), junk.size()));

        digest_memo reloaded(directory);

        REQUIRE(reloaded.digest(model) == digest_of("first content"));

        const std::vector<std::uint8_t> rewritten = read(memo_path);

        REQUIRE(
            digest_memo_decode(rewritten.data(), rewritten.size()).has_value());
    }

    mano::tests::remove_temp_dir(root);
}
