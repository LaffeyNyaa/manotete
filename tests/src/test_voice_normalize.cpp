#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio_normalize.h"

namespace {
using manotete::engine::media::normalize_voice_chunk;
using manotete::engine::media::voice_lock_max_gain;
using manotete::engine::media::voice_lock_min_gain;
using manotete::engine::media::voice_lock_peak_ceiling;
using manotete::engine::media::voice_loudness_lock;
using manotete::engine::media::voice_target_rms;

constexpr std::uint32_t rate = 48000;
constexpr float full_scale = 32767.0f;

std::int16_t level_of(float amplitude) {
    return static_cast<std::int16_t>(amplitude * full_scale);
}

struct block_shape {
    std::uint32_t milliseconds = 0;
    float amplitude = 0.0f;
    bool spike = false;
};

/** `milliseconds` of a constant 16-bit amplitude, with an optional full-scale
    first sample standing in for a plosive onset. */
std::vector<std::int16_t> pcm_block(block_shape shape) {
    const std::size_t count =
        static_cast<std::size_t>(rate) * shape.milliseconds / 1000u;

    std::vector<std::int16_t> samples(count, level_of(shape.amplitude));

    if (shape.spike && !samples.empty()) {
        samples.front() = 32767;
    }

    return samples;
}

/** The gain the exact stored integer level implies, so the assertions never
    reintroduce the float->int16 rounding the block itself dropped. */
float expected_gain(float amplitude) {
    return voice_target_rms /
           (static_cast<float>(level_of(amplitude)) / full_scale);
}
} // namespace

TEST_CASE("one locked gain serves a whole utterance", "[voice_normalize]") {
    SECTION("the first measurable chunk locks and scales itself") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.1f});

        const float gain = normalize_voice_chunk(lock, chunk, rate, false);

        REQUIRE(lock.locked);
        REQUIRE(gain == Catch::Approx(expected_gain(0.1f)).margin(1e-3f));

        const float scaled = static_cast<float>(chunk.front()) / full_scale;

        REQUIRE(scaled == Catch::Approx(voice_target_rms).margin(1e-3f));
    }

    SECTION("the gain stays inside the clamp range") {
        voice_loudness_lock quiet;

        std::vector<std::int16_t> weak =
            pcm_block({.milliseconds = 80, .amplitude = 0.03f});

        REQUIRE(normalize_voice_chunk(quiet, weak, rate, false) ==
                Catch::Approx(voice_lock_max_gain));

        voice_loudness_lock loud;

        std::vector<std::int16_t> hot =
            pcm_block({.milliseconds = 80, .amplitude = 0.99f});

        REQUIRE(normalize_voice_chunk(loud, hot, rate, false) ==
                Catch::Approx(voice_lock_min_gain));
    }

    SECTION("a full-scale onset lowers the locked gain to the ceiling") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.03f, .spike = true});

        REQUIRE(normalize_voice_chunk(lock, chunk, rate, false) ==
                Catch::Approx(voice_lock_peak_ceiling));
    }

    SECTION("near-silent chunks never enter the measurement") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> silence =
            pcm_block({.milliseconds = 80, .amplitude = 0.0f});

        REQUIRE(normalize_voice_chunk(lock, silence, rate, false) == 1.0f);
        REQUIRE_FALSE(lock.locked);

        std::vector<std::int16_t> speech =
            pcm_block({.milliseconds = 80, .amplitude = 0.1f});

        const float gain = normalize_voice_chunk(lock, speech, rate, false);

        REQUIRE(gain == Catch::Approx(expected_gain(0.1f)).margin(1e-3f));
        REQUIRE(silence.front() == 0);
    }

    SECTION("measurement accumulates to 50 ms then later chunks reuse it") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> first =
            pcm_block({.milliseconds = 25, .amplitude = 0.1f});

        REQUIRE(normalize_voice_chunk(lock, first, rate, false) == 1.0f);
        REQUIRE_FALSE(lock.locked);

        std::vector<std::int16_t> second =
            pcm_block({.milliseconds = 25, .amplitude = 0.1f});

        const float fixed = normalize_voice_chunk(lock, second, rate, false);

        REQUIRE(lock.locked);
        REQUIRE(fixed == Catch::Approx(expected_gain(0.1f)).margin(1e-3f));

        std::vector<std::int16_t> louder =
            pcm_block({.milliseconds = 80, .amplitude = 0.6f});

        REQUIRE(normalize_voice_chunk(lock, louder, rate, false) == fixed);
    }

    SECTION("a whole preset file locks as one closing block") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> file =
            pcm_block({.milliseconds = 10, .amplitude = 0.12f});

        const float gain = normalize_voice_chunk(lock, file, rate, true);

        REQUIRE(lock.locked);
        REQUIRE(gain == Catch::Approx(expected_gain(0.12f)).margin(1e-3f));

        std::vector<std::int16_t> later =
            pcm_block({.milliseconds = 80, .amplitude = 0.05f});

        REQUIRE(normalize_voice_chunk(lock, later, rate, false) == gain);
    }

    SECTION("empty input or rate never locks the gain") {
        voice_loudness_lock lock;
        std::vector<std::int16_t> none;

        REQUIRE(normalize_voice_chunk(lock, none, rate, true) == 1.0f);

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.1f});

        REQUIRE(normalize_voice_chunk(lock, chunk, 0, false) == 1.0f);
        REQUIRE_FALSE(lock.locked);
    }
}
