#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/game/play/voice_rules.h"

namespace {
using manotete::engine::media::clip;
using manotete::engine::media::reverb_send;
using manotete::engine::media::voice_gains;
using manotete::engine::media::voice_pose;
using manotete::engine::media::audio_detail::append_voice;
using manotete::engine::media::audio_detail::audio_state;
using manotete::engine::media::audio_detail::voice_utterance;
using manotete::game::play::compute_voice_gains;
using manotete::game::play::make_voice_rule;
using manotete::game::play::pack_voice_context;
using manotete::game::play::voice_floor_blocked;
using position = std::array<float, 3>;

/// Equal-power panning splits the source across both channels.
constexpr float centre = 0.70710678F;

position make_position(float x, float y, float z) { return {x, y, z}; }

/// The mixer only null-checks the stream handle, so the state's own address
/// stands in for a real SDL_AudioStream.
SDL_AudioStream *fake_stream(audio_state &state) {
    return std::bit_cast<SDL_AudioStream *>(
        std::bit_cast<std::uintptr_t>(&state));
}
} // namespace

TEST_CASE("the voice rule mixes volume, distance, floor and pan",
          "[voice_gains]") {
    const position listener = make_position(0.0F, 0.0F, 0.0F);

    SECTION("volume scales the equal power centre gain") {
        for (const float volume : {1.0F, 0.5F}) {
            const voice_gains g = compute_voice_gains(
                listener, {.position = listener, .yaw = 0.0F}, volume);

            REQUIRE(g.left == Catch::Approx(volume * centre).margin(1e-6F));
            REQUIRE(g.right == Catch::Approx(g.left).margin(1e-6F));
        }
    }

    SECTION("distance attenuates linearly") {
        const std::array cases = std::to_array<std::pair<position, float>>({
            {make_position(0.0F, 0.0F, 2.5F), 0.5F},
            {make_position(0.0F, 1.0F, 0.0F), 0.8F},
        });

        for (const auto &[source, factor] : cases) {
            const voice_gains g = compute_voice_gains(
                source, {.position = listener, .yaw = 0.0F}, 1.0F);

            REQUIRE(g.left == Catch::Approx(factor * centre).margin(1e-6F));
        }
    }

    SECTION("a source at or beyond the maximum distance is silent") {
        for (const position source : {
                 make_position(5.0F, 0.0F, 0.0F),
                 make_position(8.0F, 0.0F, 0.0F),
             }) {
            const voice_gains g = compute_voice_gains(
                source, {.position = listener, .yaw = 0.0F}, 1.0F);

            REQUIRE(g.left == Catch::Approx(0.0F));
            REQUIRE(g.right == Catch::Approx(0.0F));
        }
    }

    SECTION("a floor change silences the voice completely") {
        REQUIRE(voice_floor_blocked(make_position(0.0F, 1.6F, 0.0F),
                                    make_position(0.0F, 1.4F, 0.0F)));

        REQUIRE_FALSE(voice_floor_blocked(make_position(0.0F, 2.9F, 0.0F),
                                          make_position(0.0F, 2.1F, 0.0F)));

        for (const position source : {
                 make_position(0.0F, 3.0F, 0.0F),
                 make_position(0.0F, -3.0F, 0.0F),
             }) {
            const voice_gains g = compute_voice_gains(
                source, {.position = listener, .yaw = 0.0F}, 1.0F);

            REQUIRE(g.left == 0.0F);
            REQUIRE(g.right == 0.0F);
        }

        const voice_gains near =
            compute_voice_gains(make_position(0.0F, 0.5F, 0.0F),
                                {.position = listener, .yaw = 0.0F}, 1.0F);

        REQUIRE(near.left > 0.0F);
    }

    SECTION("the mix pans toward the source side") {
        const voice_gains right =
            compute_voice_gains(make_position(2.0F, 0.0F, 0.0F),
                                {.position = listener, .yaw = 0.0F}, 1.0F);

        REQUIRE(right.right > right.left);

        const voice_gains left =
            compute_voice_gains(make_position(-2.0F, 0.0F, 0.0F),
                                {.position = listener, .yaw = 0.0F}, 1.0F);

        REQUIRE(left.left > left.right);
    }

    SECTION("a voice chunk without a sample rate is rejected") {
        audio_state s;
        s.stream = fake_stream(s);
        const void *owner = &s;
        const voice_pose origin = {.position = listener};
        clip chunk;
        chunk.sample_rate = 0;
        chunk.samples = {0.5F};

        append_voice(s, {.speaker = 1, .utterance = 7}, chunk, origin, true,
                     owner);

        REQUIRE(s.channels.empty());
        chunk.sample_rate = 48000;

        append_voice(s, {.speaker = 1, .utterance = 7}, chunk, origin, false,
                     owner);

        REQUIRE(s.channels.size() == 1);
        REQUIRE(s.channels.front().utterances.size() == 1);
        REQUIRE_FALSE(s.channels.front().utterances.front().ended);
        clip closing;
        closing.sample_rate = 0;

        append_voice(s, {.speaker = 1, .utterance = 7}, closing, origin, true,
                     owner);

        REQUIRE(s.channels.front().utterances.front().ended);
    }

    SECTION("a mixer with no rule installed sounds centered and dry") {
        audio_state s;
        s.stream = fake_stream(s);
        s.voice_volume = 0.5F;
        clip chunk;
        chunk.sample_rate = 48000;
        chunk.samples = {0.5F};

        append_voice(s, {.speaker = 1, .utterance = 7}, chunk,
                     {.position = listener}, false, &s);

        const voice_utterance &u = s.channels.front().utterances.front();
        REQUIRE(u.target.left == Catch::Approx(0.5F * centre).margin(1e-6F));
        REQUIRE(u.target.right == Catch::Approx(u.target.left).margin(1e-6F));
        REQUIRE(u.send == reverb_send::Dry);
    }

    SECTION("the installed rule answers once for gains and send") {
        audio_state s;
        s.stream = fake_stream(s);
        s.rule = manotete::game::play::make_voice_rule();

        const voice_pose upstairs = {
            .position = make_position(0.0F, 1.6F, 0.0F),
            .context = pack_voice_context({.scene = 1, .indoor_echo = false}),
        };

        s.listener_context =
            pack_voice_context({.scene = 0, .indoor_echo = false});

        clip chunk;
        chunk.sample_rate = 48000;
        chunk.samples = {0.5F};

        append_voice(s, {.speaker = 1, .utterance = 7}, chunk, upstairs, false,
                     &s);

        const voice_utterance &u = s.channels.front().utterances.front();
        REQUIRE(u.target.left == 0.0F);
        REQUIRE(u.target.right == 0.0F);
        REQUIRE(u.send == reverb_send::Wall);
    }
}
