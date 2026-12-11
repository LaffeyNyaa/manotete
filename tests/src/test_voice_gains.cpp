#include <array>
#include <cmath>
#include <utility>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/audio_voice.h"

namespace {
using manotete::engine::media::clip;
using manotete::engine::media::compute_voice_gains;
using manotete::engine::media::voice_floor_blocked;
using manotete::engine::media::voice_gains;
using manotete::engine::media::audio_detail::append_voice;
using manotete::engine::media::audio_detail::audio_state;
using position = std::array<float, 3>;
const float centre = std::sqrt(0.5f);
position make_position(float x, float y, float z) { return {x, y, z}; }
} // namespace

TEST_CASE("compute_voice_gains mixes volume, distance, floor and pan",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("volume scales the equal power centre gain") {
        for (const float volume : {1.0f, 0.5f}) {
            const voice_gains g =
                compute_voice_gains(listener, {listener, 0.0f}, volume);

            REQUIRE(g.left == Catch::Approx(volume * centre).margin(1e-6f));
            REQUIRE(g.right == Catch::Approx(g.left).margin(1e-6f));
        }
    }

    SECTION("distance attenuates linearly") {
        const std::pair<position, float> cases[] = {
            {make_position(0.0f, 0.0f, 2.5f), 0.5f},
            {make_position(0.0f, 1.0f, 0.0f), 0.8f},
        };

        for (const auto &[source, factor] : cases) {
            const voice_gains g =
                compute_voice_gains(source, {listener, 0.0f}, 1.0f);

            REQUIRE(g.left == Catch::Approx(factor * centre).margin(1e-6f));
        }
    }

    SECTION("a source at or beyond the maximum distance is silent") {
        for (const position source : {make_position(5.0f, 0.0f, 0.0f),
                                      make_position(8.0f, 0.0f, 0.0f)}) {
            const voice_gains g =
                compute_voice_gains(source, {listener, 0.0f}, 1.0f);

            REQUIRE(g.left == Catch::Approx(0.0f));
            REQUIRE(g.right == Catch::Approx(0.0f));
        }
    }

    SECTION("a floor change silences the voice completely") {
        REQUIRE(voice_floor_blocked(make_position(0.0f, 1.6f, 0.0f),
                                    make_position(0.0f, 1.4f, 0.0f)));

        REQUIRE_FALSE(voice_floor_blocked(make_position(0.0f, 2.9f, 0.0f),
                                          make_position(0.0f, 2.1f, 0.0f)));

        for (const position source : {make_position(0.0f, 3.0f, 0.0f),
                                      make_position(0.0f, -3.0f, 0.0f)}) {
            const voice_gains g =
                compute_voice_gains(source, {listener, 0.0f}, 1.0f);

            REQUIRE(g.left == 0.0f);
            REQUIRE(g.right == 0.0f);
        }

        const voice_gains near = compute_voice_gains(
            make_position(0.0f, 0.5f, 0.0f), {listener, 0.0f}, 1.0f);

        REQUIRE(near.left > 0.0f);
    }

    SECTION("the mix pans toward the source side") {
        const voice_gains right = compute_voice_gains(
            make_position(2.0f, 0.0f, 0.0f), {listener, 0.0f}, 1.0f);

        REQUIRE(right.right > right.left);

        const voice_gains left = compute_voice_gains(
            make_position(-2.0f, 0.0f, 0.0f), {listener, 0.0f}, 1.0f);

        REQUIRE(left.left > left.right);
    }

    SECTION("a voice chunk without a sample rate is rejected") {
        audio_state s;
        s.stream = reinterpret_cast<SDL_AudioStream *>(&s);
        const void *owner = &s;
        const position &origin = listener;
        clip chunk;
        chunk.sample_rate = 0;
        chunk.samples = {0.5f};
        append_voice(s, {1, 7}, chunk, origin.data(), true, -1, false, owner);
        REQUIRE(s.channels.empty());
        chunk.sample_rate = 48000;
        append_voice(s, {1, 7}, chunk, origin.data(), false, -1, false, owner);
        REQUIRE(s.channels.size() == 1);
        REQUIRE(s.channels.front().utterances.size() == 1);
        REQUIRE_FALSE(s.channels.front().utterances.front().ended);
        clip closing;
        closing.sample_rate = 0;
        append_voice(s, {1, 7}, closing, origin.data(), true, -1, false, owner);
        REQUIRE(s.channels.front().utterances.front().ended);
    }
}
