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

position make_position(float x, float y, float z) { return {x, y, z}; }

} // namespace

TEST_CASE("compute_voice_gains scales the equal-power gain by volume",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    for (float volume : {1.0f, 0.5f}) {
        const voice_gains g =
            compute_voice_gains(listener, listener, 0.0f, volume);

        REQUIRE(g.left ==
                Catch::Approx(volume * std::sqrt(0.5f)).margin(1e-6f));

        REQUIRE(g.right ==
                Catch::Approx(volume * std::sqrt(0.5f)).margin(1e-6f));

        REQUIRE(g.left == Catch::Approx(g.right).margin(1e-6f));
    }
}

TEST_CASE("compute_voice_gains attenuates linearly with distance",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    const std::pair<position, float> attenuation_cases[] = {
        {make_position(0.0f, 0.0f, 2.5f), 0.5f},
        {make_position(0.0f, 1.0f, 0.0f), 0.8f},
    };

    for (const auto &[source, factor] : attenuation_cases) {
        const voice_gains g = compute_voice_gains(source, listener, 0.0f, 1.0f);

        REQUIRE(g.left ==
                Catch::Approx(factor * std::sqrt(0.5f)).margin(1e-6f));

        REQUIRE(g.right ==
                Catch::Approx(factor * std::sqrt(0.5f)).margin(1e-6f));
    }
}

TEST_CASE("compute_voice_gains is silent at and beyond the maximum distance",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    for (position source :
         {make_position(5.0f, 0.0f, 0.0f), make_position(8.0f, 0.0f, 0.0f)}) {
        const voice_gains g = compute_voice_gains(source, listener, 0.0f, 1.0f);
        REQUIRE(g.left == Catch::Approx(0.0f));
        REQUIRE(g.right == Catch::Approx(0.0f));
    }
}

TEST_CASE("voice_floor_blocked sorts both positions into floors",
          "[voice_gains]") {
    REQUIRE(voice_floor_blocked(make_position(0.0f, 1.6f, 0.0f),
                                make_position(0.0f, 1.4f, 0.0f)));

    REQUIRE_FALSE(voice_floor_blocked(make_position(0.0f, 2.9f, 0.0f),
                                      make_position(0.0f, 2.1f, 0.0f)));
}

TEST_CASE("compute_voice_gains is silent only across a floor change",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    for (position source :

         {make_position(0.0f, 3.0f, 0.0f), make_position(0.0f, -3.0f, 0.0f),
          make_position(0.0f, 6.0f, 0.0f)}) {
        const voice_gains g = compute_voice_gains(source, listener, 0.0f, 1.0f);
        REQUIRE(g.left == 0.0f);
        REQUIRE(g.right == 0.0f);
    }

    {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, 0.5f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left > 0.0f);
        REQUIRE(g.right > 0.0f);
    }

    {
        const voice_gains g =
            compute_voice_gains(make_position(2.0f, 4.0f, 0.0f),
                                make_position(0.0f, 3.0f, 0.0f), 0.0f, 1.0f);

        REQUIRE(g.left > 0.0f);
        REQUIRE(g.right > 0.0f);
    }
}

TEST_CASE("a voice chunk without a sample rate is rejected", "[voice_gains]") {
    audio_state state;
    state.stream = reinterpret_cast<SDL_AudioStream *>(&state);
    const position origin = make_position(0.0f, 0.0f, 0.0f);
    const void *owner = &state;
    clip chunk;
    chunk.sample_rate = 0;
    chunk.samples = {0.5f};

    append_voice(state, 1, 7, chunk, origin.data(), true, -1, false, owner);
    REQUIRE(state.channels.empty());
    chunk.sample_rate = 48000;
    append_voice(state, 1, 7, chunk, origin.data(), false, -1, false, owner);
    REQUIRE(state.channels.size() == 1);
    REQUIRE(state.channels.front().utterances.size() == 1);
    REQUIRE_FALSE(state.channels.front().utterances.front().ended);
    clip closing;
    closing.sample_rate = 0;
    append_voice(state, 1, 7, closing, origin.data(), true, -1, false, owner);
    REQUIRE(state.channels.front().utterances.front().ended);
}

TEST_CASE("compute_voice_gains pans toward the source side", "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    const voice_gains right = compute_voice_gains(
        make_position(2.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

    REQUIRE(right.right > right.left);

    const voice_gains left = compute_voice_gains(
        make_position(-2.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

    REQUIRE(left.left > left.right);
}
