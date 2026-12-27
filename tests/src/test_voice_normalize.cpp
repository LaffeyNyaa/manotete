#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio_normalize.h"

namespace {
/// One synthesized block: its length, amplitude, DC offset and whether a spike
/// opens it; bundled so the numbers cannot land in the wrong slot.
struct block_shape {
    std::uint32_t milliseconds = 0;
    float amplitude = 0.0F;
    float offset = 0.0F;
    bool spike = false;
};

using manotete::engine::media::voice_lock_max_gain;
using manotete::engine::media::voice_lock_min_gain;
using manotete::engine::media::voice_lock_peak_ceiling;
using manotete::engine::media::voice_loudness_lock;
using manotete::engine::media::voice_normalizer;
using manotete::engine::media::voice_target_rms;

constexpr std::uint32_t rate = 48000;
constexpr float full_scale = 32767.0F;

std::int16_t level_of(float amplitude) {
    return static_cast<std::int16_t>(amplitude * full_scale);
}

/// `milliseconds` of a full-scale-alternating tone at `shape.amplitude` plus
/// `shape.offset` of DC, with an optional full-scale first sample standing in
/// for a plosive onset. Alternating rather than constant, because the lock
/// measures DC-free loudness: a constant block is silence by that measure no
/// matter its level.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<std::int16_t> pcm_block(block_shape shape) {
    const std::size_t count =
        static_cast<std::size_t>(rate) * shape.milliseconds / 1000U;

    const std::int16_t level = level_of(shape.amplitude);
    const std::int16_t offset = level_of(shape.offset);

    std::vector<std::int16_t> samples(count, offset);

    for (std::size_t index = 0; index < count; ++index) {
        const std::int16_t sign = index % 2U == 0U ? 1 : -1;
        const auto value = static_cast<std::int16_t>(offset + (sign * level));
        samples.at(index) = value;
    }

    if (shape.spike && !samples.empty()) {
        samples.front() = 32767;
    }

    return samples;
}

/// The gain the exact stored integer level implies, so the assertions never
/// reintroduce the float->int16 rounding the block itself dropped.
float expected_gain(float amplitude) {
    return voice_target_rms /
           (static_cast<float>(level_of(amplitude)) / full_scale);
}
} // namespace

TEST_CASE("one locked gain serves a whole utterance", "[voice_normalize]") {
    SECTION("the first measurable chunk locks and scales itself") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.1F});

        const float gain =
            voice_normalizer::normalize_chunk(lock, chunk, rate, false);

        REQUIRE(lock.locked);
        REQUIRE(gain == Catch::Approx(expected_gain(0.1F)).margin(1e-3F));

        const float scaled = static_cast<float>(chunk.front()) / full_scale;

        REQUIRE(scaled == Catch::Approx(voice_target_rms).margin(1e-3F));
    }

    SECTION("the gain stays inside the clamp range") {
        voice_loudness_lock quiet;

        std::vector<std::int16_t> weak =
            pcm_block({.milliseconds = 80, .amplitude = 0.03F});

        REQUIRE(voice_normalizer::normalize_chunk(quiet, weak, rate, false) ==
                Catch::Approx(voice_lock_max_gain));

        voice_loudness_lock loud;

        std::vector<std::int16_t> hot =
            pcm_block({.milliseconds = 80, .amplitude = 0.99F});

        REQUIRE(voice_normalizer::normalize_chunk(loud, hot, rate, false) ==
                Catch::Approx(voice_lock_min_gain));
    }

    SECTION("a full-scale onset lowers the locked gain to the ceiling") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.03F, .spike = true});

        REQUIRE(voice_normalizer::normalize_chunk(lock, chunk, rate, false) ==
                Catch::Approx(voice_lock_peak_ceiling));
    }

    SECTION("near-silent chunks never enter the measurement") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> silence =
            pcm_block({.milliseconds = 80, .amplitude = 0.0F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, silence, rate, false) ==
                1.0F);

        REQUIRE_FALSE(lock.locked);

        std::vector<std::int16_t> speech =
            pcm_block({.milliseconds = 80, .amplitude = 0.1F});

        const float gain =
            voice_normalizer::normalize_chunk(lock, speech, rate, false);

        REQUIRE(gain == Catch::Approx(expected_gain(0.1F)).margin(1e-3F));
        REQUIRE(silence.front() == 0);
    }

    SECTION("measurement accumulates to 50 ms then later chunks reuse it") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> first =
            pcm_block({.milliseconds = 25, .amplitude = 0.1F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, first, rate, false) ==
                1.0F);

        REQUIRE_FALSE(lock.locked);

        std::vector<std::int16_t> second =
            pcm_block({.milliseconds = 25, .amplitude = 0.1F});

        const float fixed =
            voice_normalizer::normalize_chunk(lock, second, rate, false);

        REQUIRE(lock.locked);
        REQUIRE(fixed == Catch::Approx(expected_gain(0.1F)).margin(1e-3F));

        std::vector<std::int16_t> louder =
            pcm_block({.milliseconds = 80, .amplitude = 0.6F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, louder, rate, false) ==
                fixed);
    }

    SECTION("a whole preset file locks as one closing block") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> file =
            pcm_block({.milliseconds = 10, .amplitude = 0.12F});

        const float gain =
            voice_normalizer::normalize_chunk(lock, file, rate, true);

        REQUIRE(lock.locked);
        REQUIRE(gain == Catch::Approx(expected_gain(0.12F)).margin(1e-3F));

        std::vector<std::int16_t> later =
            pcm_block({.milliseconds = 80, .amplitude = 0.05F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, later, rate, false) ==
                gain);
    }

    SECTION("empty input or rate never locks the gain") {
        voice_loudness_lock lock;
        std::vector<std::int16_t> none;

        REQUIRE(voice_normalizer::normalize_chunk(lock, none, rate, true) ==
                1.0F);

        std::vector<std::int16_t> chunk =
            pcm_block({.milliseconds = 80, .amplitude = 0.1F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, chunk, 0, false) ==
                1.0F);

        REQUIRE_FALSE(lock.locked);
    }

    SECTION("a DC offset on silence never enters the measurement") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> biased =
            pcm_block({.milliseconds = 80, .amplitude = 0.0F, .offset = 0.03F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, biased, rate, false) ==
                1.0F);

        REQUIRE_FALSE(lock.locked);
        REQUIRE(lock.measured == 0U);

        std::vector<std::int16_t> speech =
            pcm_block({.milliseconds = 80, .amplitude = 0.1F});

        REQUIRE(voice_normalizer::normalize_chunk(lock, speech, rate, false) ==
                Catch::Approx(expected_gain(0.1F)).margin(1e-3F));
    }

    SECTION("a locked gain ramps in over neighbouring chunks") {
        voice_loudness_lock lock;

        float previous = lock.applied_gain;
        bool locked_seen = false;

        for (int index = 0; index < 30; ++index) {
            std::vector<std::int16_t> chunk =
                pcm_block({.milliseconds = 10, .amplitude = 0.1F});

            voice_normalizer::apply_chunk(
                lock, chunk, {.sample_rate = rate, .closing = false});

            if (!locked_seen && lock.locked) {
                const float head =
                    std::fabs(static_cast<float>(chunk.front())) / full_scale;

                const float tail =
                    std::fabs(static_cast<float>(chunk.back())) / full_scale;

                REQUIRE(head < tail);
                REQUIRE(tail > 0.0F);
                REQUIRE(head / tail < 0.9F);
            }

            REQUIRE(lock.applied_gain >= previous);
            REQUIRE(lock.applied_gain - previous < 1.0F);
            REQUIRE(lock.applied_gain <= lock.gain);

            locked_seen = locked_seen || lock.locked;
            previous = lock.applied_gain;
        }

        REQUIRE(locked_seen);
        REQUIRE(lock.gain == Catch::Approx(expected_gain(0.1F)).margin(1e-3F));
        REQUIRE(lock.applied_gain == Catch::Approx(lock.gain).margin(1e-4F));
    }

    SECTION("a closing chunk still glides but lands on the locked gain") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> whole =
            pcm_block({.milliseconds = 30, .amplitude = 0.1F});

        voice_normalizer::apply_chunk(lock, whole,
                                      {.sample_rate = rate, .closing = true});

        REQUIRE(lock.locked);
        REQUIRE(lock.applied_gain == Catch::Approx(lock.gain).margin(1e-4F));

        const float head =
            std::fabs(static_cast<float>(whole.front())) / full_scale;

        const float tail =
            std::fabs(static_cast<float>(whole.back())) / full_scale;

        REQUIRE(head < tail);
        REQUIRE(tail / 0.1F == Catch::Approx(lock.gain).margin(1e-3F));
    }

    SECTION("a closing chunk shorter than the ramp still completes it") {
        voice_loudness_lock lock;

        std::vector<std::int16_t> stub =
            pcm_block({.milliseconds = 2, .amplitude = 0.1F});

        voice_normalizer::apply_chunk(lock, stub,
                                      {.sample_rate = rate, .closing = true});

        REQUIRE(lock.locked);
        REQUIRE(lock.applied_gain == Catch::Approx(lock.gain).margin(1e-4F));
    }
}
