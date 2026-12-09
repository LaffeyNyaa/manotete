#include <cstdint>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/game/assets/voice_tail.h"

namespace {

using manotete::game::assets::voice_chunk;
using manotete::game::assets::voice_tail;
using manotete::game::assets::voice_tail_process;
using manotete::game::assets::voice_tail_rms_of;

voice_chunk make_chunk(std::uint32_t utterance, bool last,
                       std::vector<std::int16_t> samples) {
    voice_chunk chunk;
    chunk.utterance = utterance;
    chunk.sample_rate = 24000;
    chunk.frame_count = static_cast<std::uint32_t>(samples.size());
    chunk.last = last;
    chunk.samples = std::move(samples);
    return chunk;
}

std::vector<std::int16_t> loud_samples(std::size_t count) {
    return std::vector<std::int16_t>(count, 16384);
}

std::vector<std::int16_t> quiet_samples(std::size_t count) {
    return std::vector<std::int16_t>(count, 131);
}

std::vector<voice_chunk> step(voice_tail &tail, voice_chunk chunk) {
    std::vector<voice_chunk> deliver;
    voice_tail_process(tail, std::move(chunk), deliver);
    return deliver;
}

} // namespace

TEST_CASE("voice_tail_rms_of measures pcm loudness", "[voice_tail]") {
    REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 0)) == 0.0f);

    REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 32767)) ==
            Catch::Approx(1.0f));

    REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 16384)) ==
            Catch::Approx(16384.0f / 32767.0f));
}

TEST_CASE("the trailing trim holds quiet chunks until speech continues",
          "[voice_tail]") {
    voice_tail tail;

    const std::vector<voice_chunk> first =
        step(tail, make_chunk(1, false, loud_samples(4)));

    REQUIRE(first.size() == 1);

    const std::vector<voice_chunk> quiet =
        step(tail, make_chunk(1, false, quiet_samples(4)));

    REQUIRE(quiet.empty());
    REQUIRE(tail.held.size() == 1);

    const std::vector<voice_chunk> resumed =
        step(tail, make_chunk(1, false, loud_samples(4)));

    REQUIRE(resumed.size() == 2);
    REQUIRE(resumed[0].samples == quiet_samples(4));
    REQUIRE(resumed[1].samples == loud_samples(4));
    REQUIRE(tail.held.empty());
}

TEST_CASE("a soft onset passes without waiting", "[voice_tail]") {
    voice_tail tail;

    const std::vector<voice_chunk> deliver =
        step(tail, make_chunk(1, false, quiet_samples(4)));

    REQUIRE(deliver.size() == 1);
    REQUIRE(deliver[0].samples == quiet_samples(4));
    REQUIRE(tail.held.empty());
}

TEST_CASE("the closing chunk discards the held tail", "[voice_tail]") {
    voice_tail tail;
    step(tail, make_chunk(1, false, loud_samples(4)));
    step(tail, make_chunk(1, false, quiet_samples(4)));
    REQUIRE(tail.held.size() == 1);

    const std::vector<voice_chunk> closing =
        step(tail, make_chunk(1, true, {}));

    REQUIRE(closing.size() == 1);
    REQUIRE(closing[0].last);
    REQUIRE(tail.held.empty());
}

TEST_CASE("a new utterance drops the tail held for the previous one",
          "[voice_tail]") {
    voice_tail tail;
    step(tail, make_chunk(1, false, loud_samples(4)));
    step(tail, make_chunk(1, false, quiet_samples(4)));
    REQUIRE(tail.held.size() == 1);

    const std::vector<voice_chunk> next =
        step(tail, make_chunk(2, false, loud_samples(4)));

    REQUIRE(next.size() == 1);
    REQUIRE(next[0].utterance == 2);
    REQUIRE(tail.held.empty());
}

TEST_CASE("a capped utterance keeps its speech and drops the noise tail",
          "[voice_tail]") {
    voice_tail tail;

    const std::vector<voice_chunk> first =
        step(tail, make_chunk(1, false, loud_samples(4)));

    REQUIRE(first.size() == 1);
    step(tail, make_chunk(1, false, quiet_samples(4)));
    step(tail, make_chunk(1, false, quiet_samples(8)));
    REQUIRE(tail.held.size() == 2);

    const std::vector<voice_chunk> closing =
        step(tail, make_chunk(1, true, {}));

    REQUIRE(closing.size() == 1);
    REQUIRE(closing[0].last);
    REQUIRE(tail.held.empty());
}
