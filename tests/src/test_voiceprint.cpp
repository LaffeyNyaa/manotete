#include <cstdint>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/voiceprint_cache.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::core::sha256;
using manotete::engine::core::sha256_digest;
using manotete::engine::platform::file::exists;
using manotete::engine::platform::file::join;
using manotete::engine::platform::file::write;
using manotete::game::assets::voiceprint_cache;
using manotete::game::assets::voiceprint_decode;
using manotete::game::assets::voiceprint_encode;
using manotete::game::assets::voiceprint_entry;
using manotete::game::assets::voiceprint_file_name;
using manotete::game::assets::voiceprint_revision;

sha256_digest digest_of(const char *text) {
    return sha256(text, std::strlen(text));
}

/** Ramp fixture: `count` floats from `value`, stepping by one. Bundled so a
    length can never land in the start's slot at a call. */
struct ramp_shape {
    std::size_t count = 0;
    float value = 0.0f;
};

std::vector<float> voice_print(const ramp_shape &shape) {
    std::vector<float> embedding(shape.count);
    std::iota(embedding.begin(), embedding.end(), shape.value);
    return embedding;
}

voiceprint_entry make_entry(std::uint32_t revision, const std::string &sample,
                            const std::string &model, std::size_t count) {
    return voiceprint_entry{.revision = revision,
                            .sample = digest_of(sample.c_str()),
                            .model = digest_of(model.c_str()),
                            .embedding = voice_print({count, 0.25f})};
}
} // namespace

TEST_CASE("a voiceprint survives its file format and the encoder cache",
          "[voiceprint]") {
    SECTION("an entry roundtrips and rejects malformed bytes") {
        const voiceprint_entry source =
            make_entry(voiceprint_revision, "sample", "model", 1024);

        const std::vector<std::uint8_t> bytes = voiceprint_encode(source);
        const auto parsed = voiceprint_decode(bytes.data(), bytes.size());
        REQUIRE(parsed.has_value());

        if (parsed) {
            REQUIRE(parsed->sample == source.sample);
            REQUIRE(parsed->model == source.model);
            REQUIRE(parsed->embedding == source.embedding);
        }

        REQUIRE_FALSE(voiceprint_decode(nullptr, 0).has_value());

        REQUIRE_FALSE(
            voiceprint_decode(bytes.data(), bytes.size() - 1).has_value());

        std::vector<std::uint8_t> longer = bytes;
        longer.push_back(0);

        REQUIRE_FALSE(
            voiceprint_decode(longer.data(), longer.size()).has_value());
    }

    SECTION("the cache reads back what it stored for the same sample") {
        const std::string user_dir = manotete::tests::make_temp_dir();
        const sha256_digest sample = digest_of("the sample");
        const sha256_digest model = digest_of("the model");
        const std::vector<float> embedding = voice_print({64, 1.5f});

        {
            voiceprint_cache cache(user_dir);
            std::vector<float> found;
            REQUIRE_FALSE(cache.load(sample, model, found));
            cache.store(sample, model, embedding);
            REQUIRE(cache.load(sample, model, found));
            REQUIRE(found == embedding);
        }

        voiceprint_cache reloaded(user_dir);
        std::vector<float> found;
        REQUIRE(reloaded.load(sample, model, found));
        REQUIRE_FALSE(reloaded.load(sample, digest_of("another model"), found));
        manotete::tests::remove_temp_dir(user_dir);
    }

    SECTION("another encoder revision discards the entry") {
        const std::string user_dir = manotete::tests::make_temp_dir();
        const sha256_digest sample = digest_of("sample");
        const sha256_digest model = digest_of("model");
        voiceprint_cache cache(user_dir);
        cache.store(sample, model, voice_print({16, 0.5f}));

        const std::string path =
            join(cache.directory(), voiceprint_file_name(sample));

        const voiceprint_entry stale =
            make_entry(voiceprint_revision + 1, "sample", "model", 16);

        const std::vector<std::uint8_t> bytes = voiceprint_encode(stale);
        REQUIRE(write(path, bytes.data(), bytes.size()));
        voiceprint_cache reopened(user_dir);
        std::vector<float> found;
        REQUIRE_FALSE(reopened.load(sample, model, found));
        REQUIRE_FALSE(exists(path));
        manotete::tests::remove_temp_dir(user_dir);
    }
}
