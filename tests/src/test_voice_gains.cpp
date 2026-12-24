#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_mixer.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/game/play/voice_rules.h"

namespace {
using manotete::engine::media::audio_mixer;
using manotete::engine::media::clip;
using manotete::engine::media::reverb_send;
using manotete::engine::media::voice_gains;
using manotete::engine::media::voice_pose;
using manotete::engine::media::audio_detail::voice_utterance;
using manotete::game::play::compute_voice_gains;
using manotete::game::play::make_voice_rule;
using manotete::game::play::pack_voice_context;
using manotete::game::play::voice_floor_blocked;
using position = std::array<float, 3>;

/// Equal-power panning splits the source across both channels.
constexpr float centre = 0.70710678F;

position make_position(float x, float y, float z) { return {x, y, z}; }

/// An unbound SDL_AudioStream for mixer tests: set_stream() queries the device
/// through SDL, so a bit-cast pointer into the mixer is not a valid stand-in.
struct test_stream {
    SDL_AudioStream *handle = nullptr;

    test_stream() {
        const SDL_AudioSpec spec = {
            .format = SDL_AUDIO_F32,
            .channels = 2,
            .freq = 48000,
        };

        handle = SDL_CreateAudioStream(&spec, &spec);
    }

    ~test_stream() {
        if (handle != nullptr) {
            SDL_DestroyAudioStream(handle);
        }
    }

    /// Hands the stream to a mixer, which owns and destroys it from then on.
    SDL_AudioStream *release() {
        SDL_AudioStream *owned = handle;
        handle = nullptr;
        return owned;
    }

    test_stream(const test_stream &) = delete;
    test_stream &operator=(const test_stream &) = delete;
    test_stream(test_stream &&) = delete;
    test_stream &operator=(test_stream &&) = delete;
};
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
        test_stream stream;
        audio_mixer s;
        s.set_stream(stream.release());
        const void *owner = &s;
        const voice_pose origin = {.position = listener};
        clip chunk;
        chunk.sample_rate = 0;
        chunk.samples = {0.5F};

        s.append_voice({.speaker = 1, .utterance = 7}, chunk, origin, true,
                       owner);

        REQUIRE(s.voice_channels().empty());
        chunk.sample_rate = 48000;

        s.append_voice({.speaker = 1, .utterance = 7}, chunk, origin, false,
                       owner);

        REQUIRE(s.voice_channels().size() == 1);
        REQUIRE(s.voice_channels().front().utterances.size() == 1);
        REQUIRE_FALSE(s.voice_channels().front().utterances.front().ended);
        clip closing;
        closing.sample_rate = 0;

        s.append_voice({.speaker = 1, .utterance = 7}, closing, origin, true,
                       owner);

        REQUIRE(s.voice_channels().front().utterances.front().ended);
    }

    SECTION("a mixer with no rule installed sounds centered and dry") {
        test_stream stream;
        audio_mixer s;
        s.set_stream(stream.release());
        s.set_voice_volume(0.5F);
        clip chunk;
        chunk.sample_rate = 48000;
        chunk.samples = {0.5F};

        s.append_voice({.speaker = 1, .utterance = 7}, chunk,
                       {.position = listener}, false, &s);

        const voice_utterance &u =
            s.voice_channels().front().utterances.front();

        REQUIRE(u.target.left == Catch::Approx(0.5F * centre).margin(1e-6F));
        REQUIRE(u.target.right == Catch::Approx(u.target.left).margin(1e-6F));
        REQUIRE(u.send == reverb_send::Dry);
    }

    SECTION("the installed rule answers once for gains and send") {
        test_stream stream;
        audio_mixer s;
        s.set_stream(stream.release());
        s.set_rule(manotete::game::play::make_voice_rule());

        const voice_pose upstairs = {
            .position = make_position(0.0F, 1.6F, 0.0F),
            .context = pack_voice_context({.scene = 1, .indoor_echo = false}),
        };

        s.set_listener({
            .context = pack_voice_context({.scene = 0, .indoor_echo = false}),
        });

        clip chunk;
        chunk.sample_rate = 48000;
        chunk.samples = {0.5F};

        s.append_voice({.speaker = 1, .utterance = 7}, chunk, upstairs, false,
                       &s);

        const voice_utterance &u =
            s.voice_channels().front().utterances.front();

        REQUIRE(u.target.left == 0.0F);
        REQUIRE(u.target.right == 0.0F);
        REQUIRE(u.send == reverb_send::Wall);
    }
}
