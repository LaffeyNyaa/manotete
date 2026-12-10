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

std::vector<std::int16_t> loud(std::size_t count) {
    return std::vector<std::int16_t>(count, 16384);
}

std::vector<std::int16_t> quiet(std::size_t count) {
    return std::vector<std::int16_t>(count, 131);
}

std::vector<voice_chunk> step(voice_tail &tail, voice_chunk chunk) {
    std::vector<voice_chunk> deliver;
    voice_tail_process(tail, std::move(chunk), deliver);
    return deliver;
}

} // namespace

TEST_CASE("voice_tail trims noise tails and keeps speech", "[voice_tail]") {
    SECTION("voice_tail_rms_of measures pcm loudness") {
        REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 0)) == 0.0f);

        REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 32767)) ==
                Catch::Approx(1.0f));

        REQUIRE(voice_tail_rms_of(std::vector<std::int16_t>(8, 16384)) ==
                Catch::Approx(16384.0f / 32767.0f));
    }

    SECTION("the trailing trim holds quiet chunks until speech continues") {
        voice_tail tail;
        const auto first = step(tail, make_chunk(1, false, loud(4)));
        REQUIRE(first.size() == 1);
        REQUIRE(step(tail, make_chunk(1, false, quiet(4))).empty());
        REQUIRE(tail.held.size() == 1);

        const auto resumed = step(tail, make_chunk(1, false, loud(4)));

        REQUIRE(resumed.size() == 2);
        REQUIRE(resumed[0].samples == quiet(4));
        REQUIRE(resumed[1].samples == loud(4));
        REQUIRE(tail.held.empty());
    }

    SECTION("a soft onset passes without waiting") {
        voice_tail tail;
        const auto deliver = step(tail, make_chunk(1, false, quiet(4)));
        REQUIRE(deliver.size() == 1);
        REQUIRE(deliver[0].samples == quiet(4));
        REQUIRE(tail.held.empty());
    }

    SECTION("the closing chunk discards the held tail") {
        voice_tail tail;
        step(tail, make_chunk(1, false, loud(4)));
        step(tail, make_chunk(1, false, quiet(4)));
        REQUIRE(tail.held.size() == 1);

        const auto closing = step(tail, make_chunk(1, true, {}));

        REQUIRE(closing.size() == 1);
        REQUIRE(closing[0].last);
        REQUIRE(tail.held.empty());
    }

    SECTION("a new utterance drops the tail held for the previous one") {
        voice_tail tail;
        step(tail, make_chunk(1, false, loud(4)));
        step(tail, make_chunk(1, false, quiet(4)));
        REQUIRE(tail.held.size() == 1);

        const auto next = step(tail, make_chunk(2, false, loud(4)));

        REQUIRE(next.size() == 1);
        REQUIRE(next[0].utterance == 2);
        REQUIRE(tail.held.empty());
    }

    SECTION("a capped utterance keeps its speech and drops the noise tail") {
        voice_tail tail;
        const auto first = step(tail, make_chunk(1, false, loud(4)));
        REQUIRE(first.size() == 1);
        step(tail, make_chunk(1, false, quiet(4)));
        step(tail, make_chunk(1, false, quiet(8)));
        REQUIRE(tail.held.size() == 2);

        const auto closing = step(tail, make_chunk(1, true, {}));

        REQUIRE(closing.size() == 1);
        REQUIRE(closing[0].last);
        REQUIRE(tail.held.empty());
    }
}
