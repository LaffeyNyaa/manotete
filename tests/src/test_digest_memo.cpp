#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/digest_memo.h"
#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

using manotete::engine::core::digest_memo;
using manotete::engine::core::digest_memo_decode;
using manotete::engine::core::digest_memo_encode;
using manotete::engine::core::digest_memo_entry;
using manotete::engine::core::digest_memo_file_name;
using manotete::engine::core::sha256;
using manotete::engine::core::sha256_digest;
using manotete::engine::core::sha256_hex;
using manotete::engine::platform::file::exists;
using manotete::engine::platform::file::join;
using manotete::engine::platform::file::modified;
using manotete::engine::platform::file::read;
using manotete::engine::platform::file::size;
using manotete::engine::platform::file::write;

sha256_digest digest_of(const char *text) {
    return sha256(text, std::strlen(text));
}

digest_memo_entry entry_of(const char *text) {
    digest_memo_entry entry;
    entry.size = 4096;
    entry.modified = 1234567890;
    entry.digest = digest_of(text);
    return entry;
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

    REQUIRE_FALSE(digest_memo_decode(nullptr, 0).has_value());

    REQUIRE_FALSE(
        digest_memo_decode(bytes.data(), bytes.size() - 1).has_value());

    std::vector<std::uint8_t> longer = bytes;
    longer.push_back(0);
    REQUIRE_FALSE(digest_memo_decode(longer.data(), longer.size()).has_value());

    std::vector<std::uint8_t> damaged = bytes;
    damaged[0] = static_cast<std::uint8_t>(damaged[0] ^ 0xFFU);

    REQUIRE_FALSE(
        digest_memo_decode(damaged.data(), damaged.size()).has_value());
}

TEST_CASE("digest memo trusts its file only while the model is untouched",
          "[digest_memo]") {
    const manotete::tests::temp_dir temp;
    const std::string &root = temp.path();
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
    trusted.digest = digest_of("remembered");

    const std::vector<std::uint8_t> encoded = digest_memo_encode(trusted);
    REQUIRE(write(memo_path, encoded.data(), encoded.size()));

    digest_memo reloaded(directory);

    REQUIRE(sha256_hex(reloaded.digest(model)) ==
            sha256_hex(digest_of("remembered")));

    make_model(root, "model.gguf", "a much longer content");
    digest_memo resized(directory);
    REQUIRE(resized.digest(model) == digest_of("a much longer content"));

    make_model(root, "model.gguf", "first content");
    const std::string junk = "not a digest memo";
    REQUIRE(write(memo_path, junk.data(), junk.size()));

    digest_memo repaired(directory);
    REQUIRE(repaired.digest(model) == digest_of("first content"));

    const std::vector<std::uint8_t> rewritten = read(memo_path);
    REQUIRE(digest_memo_decode(rewritten.data(), rewritten.size()).has_value());
}
