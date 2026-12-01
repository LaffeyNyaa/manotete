#include "mano/game/assets/voiceprint_cache.h"

#include "mano/game/net/accept_wait.h"
#include "mano/game/net/voice_prep.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <string>
#include <vector>

#include "mano/engine/platform/file.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::core::sha256;
using mano::engine::core::sha256_digest;
using mano::engine::platform::file::exists;
using mano::engine::platform::file::join;
using mano::engine::platform::file::read;
using mano::engine::platform::file::write;
using mano::game::assets::voiceprint_cache;
using mano::game::assets::voiceprint_capacity;
using mano::game::assets::voiceprint_decode;
using mano::game::assets::voiceprint_encode;
using mano::game::assets::voiceprint_entry;
using mano::game::assets::voiceprint_file_name;
using mano::game::assets::voiceprint_index;
using mano::game::assets::voiceprint_prune;
using mano::game::assets::voiceprint_revision;
using mano::game::net::accept_progress;
using mano::game::net::accept_wait;
using mano::game::net::accept_wait_of;
using mano::game::net::accept_wait_of_voice;
using mano::game::net::accept_wait_progress_of;
using mano::game::net::voice_gate_allows;
using mano::game::net::voice_gate_block;
using mano::game::net::voice_gate_block_of;
using mano::game::net::voice_gate_has_sample;
using mano::game::net::voice_gate_inputs;

sha256_digest digest_of(const char *text) {
    return sha256(text, std::strlen(text));
}

std::vector<float> voice_print(std::size_t count, float value) {
    std::vector<float> embedding(count);

    for (std::size_t index = 0; index < count; ++index) {
        embedding[index] = value + static_cast<float>(index);
    }

    return embedding;
}

voiceprint_entry make_entry(std::uint32_t revision, const std::string &sample,
                            const std::string &model, std::size_t count) {
    voiceprint_entry entry;
    entry.revision = revision;
    entry.sample = digest_of(sample.c_str());
    entry.model = digest_of(model.c_str());
    entry.embedding = voice_print(count, 0.25f);
    return entry;
}

} // namespace

TEST_CASE("voiceprint entries survive their own file format", "[voiceprint]") {
    const voiceprint_entry source =
        make_entry(voiceprint_revision, "sample", "model", 1024);

    const std::vector<std::uint8_t> bytes = voiceprint_encode(source);

    const std::optional<voiceprint_entry> parsed =
        voiceprint_decode(bytes.data(), bytes.size());

    REQUIRE(parsed.has_value());
    REQUIRE(parsed->revision == voiceprint_revision);
    REQUIRE(parsed->sample == source.sample);
    REQUIRE(parsed->model == source.model);
    REQUIRE(parsed->embedding == source.embedding);
}

TEST_CASE("voiceprint decoding rejects data it did not write", "[voiceprint]") {
    const std::vector<std::uint8_t> bytes =
        voiceprint_encode(make_entry(voiceprint_revision, "a", "b", 8));

    SECTION("empty input") {
        REQUIRE_FALSE(voiceprint_decode(nullptr, 0).has_value());
    }

    SECTION("truncated input") {
        REQUIRE_FALSE(
            voiceprint_decode(bytes.data(), bytes.size() - 1).has_value());
    }

    SECTION("trailing garbage") {
        std::vector<std::uint8_t> longer = bytes;
        longer.push_back(0);

        REQUIRE_FALSE(
            voiceprint_decode(longer.data(), longer.size()).has_value());
    }

    SECTION("broken signature") {
        std::vector<std::uint8_t> damaged = bytes;
        damaged[0] = static_cast<std::uint8_t>(damaged[0] ^ 0xFFU);

        REQUIRE_FALSE(
            voiceprint_decode(damaged.data(), damaged.size()).has_value());
    }

    SECTION("impossible voice print size") {
        std::vector<std::uint8_t> damaged = bytes;

        const std::size_t offset =
            damaged.size() - 8u * sizeof(float) - sizeof(std::uint32_t);

        std::memset(damaged.data() + offset, 0xFF, sizeof(std::uint32_t));

        REQUIRE_FALSE(
            voiceprint_decode(damaged.data(), damaged.size()).has_value());
    }
}

TEST_CASE("voiceprint index keeps the newest entries", "[voiceprint]") {
    voiceprint_index index;

    REQUIRE(voiceprint_prune(index, "a", 3).empty());
    REQUIRE(voiceprint_prune(index, "b", 3).empty());
    REQUIRE(voiceprint_prune(index, "c", 3).empty());

    REQUIRE(voiceprint_prune(index, "a", 3).empty());
    REQUIRE(voiceprint_prune(index, "d", 3) == std::vector<std::string>{"b"});
    REQUIRE(index.keys == std::vector<std::string>{"c", "a", "d"});

    const std::vector<std::string> dropped = voiceprint_prune(index, "e", 2);

    REQUIRE(dropped == std::vector<std::string>{"c", "a"});
    REQUIRE(index.keys == std::vector<std::string>{"d", "e"});

    REQUIRE(voiceprint_prune(index, "", 2).empty());
    REQUIRE(index.keys == std::vector<std::string>{"d", "e"});
}

TEST_CASE("voiceprint cache reads back what it stored", "[voiceprint]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const sha256_digest sample = digest_of("the sample");
    const sha256_digest model = digest_of("the model");
    const std::vector<float> embedding = voice_print(64, 1.5f);

    {
        voiceprint_cache cache(user_dir);
        std::vector<float> missing;

        REQUIRE_FALSE(cache.load(sample, model, missing));

        cache.store(sample, model, embedding);

        std::vector<float> found;
        REQUIRE(cache.load(sample, model, found));
        REQUIRE(found == embedding);

        REQUIRE(exists(join(cache.directory(), voiceprint_file_name(sample))));
    }

    {
        voiceprint_cache reloaded(user_dir);
        std::vector<float> found;

        REQUIRE(reloaded.load(sample, model, found));
        REQUIRE(found == embedding);

        const sha256_digest other_model = digest_of("another model");
        REQUIRE_FALSE(reloaded.load(sample, other_model, found));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("voiceprint cache discards entries it cannot trust", "[voiceprint]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const sha256_digest sample = digest_of("sample");
    const sha256_digest model = digest_of("model");

    voiceprint_cache cache(user_dir);
    cache.store(sample, model, voice_print(16, 0.5f));

    const std::string path =
        join(cache.directory(), voiceprint_file_name(sample));

    SECTION("a voice print from another encoder revision") {
        const voiceprint_entry stale =
            make_entry(voiceprint_revision + 1, "sample", "model", 16);

        const std::vector<std::uint8_t> bytes = voiceprint_encode(stale);
        REQUIRE(write(path, bytes.data(), bytes.size()));

        voiceprint_cache reopened(user_dir);

        std::vector<float> found;
        REQUIRE_FALSE(reopened.load(sample, model, found));
        REQUIRE_FALSE(exists(path));
    }

    SECTION("a file that is not a voice print at all") {
        const std::string text = "not a voice print";
        REQUIRE(write(path, text.data(), text.size()));

        voiceprint_cache reopened(user_dir);

        std::vector<float> found;
        REQUIRE_FALSE(reopened.load(sample, model, found));
    }

    SECTION("an empty voice print is never stored") {
        const sha256_digest other = digest_of("other");
        cache.store(other, model, {});

        std::vector<float> found;
        REQUIRE_FALSE(cache.load(other, model, found));

        REQUIRE_FALSE(
            exists(join(cache.directory(), voiceprint_file_name(other))));
    }
}

TEST_CASE("voiceprint cache stays inside its capacity", "[voiceprint]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const sha256_digest model = digest_of("model");

    voiceprint_cache cache(user_dir);

    const std::size_t stored = voiceprint_capacity + 4;

    for (std::size_t index = 0; index < stored; ++index) {
        const std::string name = "sample" + std::to_string(index);
        cache.store(digest_of(name.c_str()), model, voice_print(8, 0.0f));
    }

    for (std::size_t index = 0; index < 4; ++index) {
        const std::string name = "sample" + std::to_string(index);

        const std::string path = join(
            cache.directory(), voiceprint_file_name(digest_of(name.c_str())));

        REQUIRE_FALSE(exists(path));
    }

    for (std::size_t index = 4; index < stored; ++index) {
        const std::string name = "sample" + std::to_string(index);
        const sha256_digest sample = digest_of(name.c_str());

        std::vector<float> found;
        REQUIRE(cache.load(sample, model, found));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("the host only waits for a voice print it actually needs",
          "[voiceprint]") {
    voice_gate_inputs inputs{
        .synthesis_enabled = true,
        .model_ready = true,
        .role_known = true,
        .has_sample = true,
        .voice_print_ready = false,
    };

    REQUIRE_FALSE(voice_gate_allows(inputs));

    inputs.voice_print_ready = true;
    REQUIRE(voice_gate_allows(inputs));

    inputs.has_sample = false;
    REQUIRE(voice_gate_allows(inputs));

    inputs.has_sample = true;
    inputs.role_known = false;
    REQUIRE_FALSE(voice_gate_allows(inputs));

    inputs.role_known = true;
    inputs.synthesis_enabled = false;
    REQUIRE(voice_gate_allows(inputs));

    inputs.synthesis_enabled = true;
    inputs.model_ready = false;
    REQUIRE(voice_gate_allows(inputs));
}

TEST_CASE("the voice gate names why it holds a peer back", "[voiceprint]") {
    voice_gate_inputs blocked{
        .synthesis_enabled = true,
        .model_ready = true,
        .role_known = false,
        .has_sample = false,
        .voice_print_ready = false,
    };

    REQUIRE_FALSE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::RoleUnknown);

    blocked.role_known = true;
    REQUIRE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::None);

    blocked.has_sample = true;
    REQUIRE_FALSE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::PrintPending);

    blocked.voice_print_ready = true;
    REQUIRE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::None);

    blocked.voice_print_ready = false;
    REQUIRE_FALSE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::PrintPending);

    blocked.model_ready = false;
    REQUIRE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::None);

    blocked.model_ready = true;
    blocked.synthesis_enabled = false;
    REQUIRE(voice_gate_allows(blocked));
    REQUIRE(voice_gate_block_of(blocked) == voice_gate_block::None);
}

TEST_CASE("a sample without a reachable file never holds the gate",
          "[voiceprint]") {
    REQUIRE_FALSE(voice_gate_has_sample(false, "/voices/sample.wav"));
    REQUIRE_FALSE(voice_gate_has_sample(true, ""));
    REQUIRE(voice_gate_has_sample(true, "/voices/sample.wav"));
}

TEST_CASE("accept wait reasons follow a client's own progress", "[protocol]") {
    accept_progress progress{};

    REQUIRE(accept_wait_progress_of(progress) == accept_wait::Ready);

    progress.ready = true;
    REQUIRE(accept_wait_progress_of(progress) == accept_wait::Uploads);

    progress.missing = 4;
    REQUIRE(accept_wait_progress_of(progress) == accept_wait::Resources);

    progress.missing = 0;
    progress.uploads_complete = true;
    REQUIRE(accept_wait_progress_of(progress) == accept_wait::None);
}

TEST_CASE("a wait reason names the first thing that blocks the client",
          "[protocol]") {
    REQUIRE(accept_wait_of(accept_wait::Ready, accept_wait::Resources,
                           voice_gate_block::PrintPending) ==
            accept_wait::Ready);

    REQUIRE(accept_wait_of(accept_wait::None, accept_wait::Resources,
                           voice_gate_block::PrintPending) ==
            accept_wait::Resources);

    REQUIRE(accept_wait_of(accept_wait::None, accept_wait::None,
                           voice_gate_block::PrintPending) ==
            accept_wait::VoicePrint);

    REQUIRE(accept_wait_of(accept_wait::None, accept_wait::None,
                           voice_gate_block::None) == accept_wait::None);

    REQUIRE(accept_wait_of_voice(voice_gate_block::RoleUnknown) ==
            accept_wait::VoiceRole);

    REQUIRE(accept_wait_of_voice(voice_gate_block::PrintPending) ==
            accept_wait::VoicePrint);

    REQUIRE(accept_wait_of_voice(voice_gate_block::None) == accept_wait::None);
}
