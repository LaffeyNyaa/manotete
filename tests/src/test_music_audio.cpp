#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace file = manotete::engine::platform::file;

using namespace manotete::engine::media;
using Catch::Approx;

constexpr int rate = 48000;
constexpr std::size_t frames = 4096;
constexpr unsigned int serial = 3;

/// The two tones of the fixture clip, bundled so one channel's frequency
/// cannot land in the other's slot at a call.
struct stereo_hz {
    double left = 0.0;
    double right = 0.0;
};

/// One channel of a sample buffer, bundled so a stereo and a mono clip cannot
/// be traded at a call.
struct sample_view {
    std::span<const float> samples;
    std::size_t step = 1U;
    std::size_t offset = 0U;
};

std::vector<float> make_sine(const stereo_hz &hz) {
    std::vector<float> samples(frames * 2U);

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const double phase =
            2.0 * std::numbers::pi * static_cast<double>(frame) / rate;

        samples.at(frame * 2U) =
            static_cast<float>(0.5 * std::sin(phase * hz.left));

        samples.at((frame * 2U) + 1U) =
            static_cast<float>(0.5 * std::sin(phase * hz.right));
    }

    return samples;
}

double correlation(const sample_view &decoded, const sample_view &source) {
    const std::size_t decoded_count =
        decoded.samples.size() > decoded.offset
            ? (decoded.samples.size() - decoded.offset) / decoded.step
            : 0U;

    const std::size_t source_count =
        source.samples.size() > source.offset
            ? (source.samples.size() - source.offset) / source.step
            : 0U;

    const std::size_t count = std::min(decoded_count, source_count);
    double product = 0.0;
    double decoded_energy = 0.0;
    double source_energy = 0.0;

    for (std::size_t frame = 0; frame < count; ++frame) {
        const double decoded_value =
            decoded.samples.subspan(decoded.offset + (frame * decoded.step), 1U)
                .front();

        const double source_value =
            source.samples.subspan(source.offset + (frame * source.step), 1U)
                .front();

        product += decoded_value * source_value;
        decoded_energy += decoded_value * decoded_value;
        source_energy += source_value * source_value;
    }

    return product / std::sqrt(decoded_energy * source_energy);
}
} // namespace

TEST_CASE("the loudness helpers scale to the playback reference",
          "[music_audio]") {
    const std::array<float, 4> quiet{0.0001F, -0.0001F, 0.0001F, -0.0001F};
    const std::array<float, 4> loud{1.0F, 1.0F, 1.0F, 1.0F};
    const std::array<float, 4> mid{0.12F, -0.12F, 0.12F, -0.12F};

    REQUIRE(loudness_gain(quiet.data(), quiet.size()) == 16.0F);
    REQUIRE(loudness_gain(loud.data(), loud.size()) == Approx(0.30F));

    REQUIRE(loudness_gain(mid.data(), mid.size()) ==
            Approx(audio_reference_rms / 0.12F).margin(1e-5F));

    REQUIRE(music_playback_gain(2.0F, -0.5F) == 0.0F);
    REQUIRE(music_playback_gain(2.0F, 1.5F) == Approx(2.0F));
}

TEST_CASE("an encoded round trip keeps the source and its loudness",
          "[music_audio]") {
    const manotete::tests::temp_dir temp;
    const std::string &directory = temp.path();

    const std::vector<float> source =
        make_sine({.left = 440.0, .right = 660.0});

    SECTION("an ogg round trip keeps the source and its loudness") {
        const std::string ogg =
            file::join({.directory = directory, .name = "roundtrip.ogg"});

        audio::encode_ogg(
            ogg, stereo_clip{.samples = source, .sample_rate = rate}, serial);

        const stereo_clip decoded = audio::decode_ogg_stereo(ogg, 0);
        REQUIRE(decoded.sample_rate == rate);
        REQUIRE(decoded.frame_count() >= frames - 4U);

        REQUIRE(correlation({.samples = decoded.samples, .step = 2U},
                            {.samples = source, .step = 2U}) > 0.9);

        const std::size_t count = std::min(decoded.frame_count(), frames);
        double difference = 0.0;

        for (std::size_t frame = 0; frame < count; ++frame) {
            difference += std::fabs(decoded.samples.at(frame * 2U) -
                                    decoded.samples.at((frame * 2U) + 1U));
        }

        REQUIRE(difference / static_cast<double>(count) > 0.01);

        const double plain =
            loudness_gain(decoded.samples.data(), decoded.samples.size());

        REQUIRE(audio::ogg_loudness_gain(ogg) == Approx(plain).margin(1e-5F));
    }

    SECTION("damaged ogg streams are refused") {
        const std::string not_ogg =
            file::join({.directory = directory, .name = "not_ogg.ogg"});

        REQUIRE(file::file_io::write_text(not_ogg, "not an ogg stream"));

        REQUIRE_THROWS_AS(audio::decode_ogg_stereo(not_ogg, 0),
                          std::runtime_error);

        REQUIRE_THROWS_AS(audio::ogg_loudness_gain(not_ogg),
                          std::runtime_error);
    }

    SECTION("mono samples become an ogg both decoders can read") {
        const std::string mono_ogg =
            file::join({.directory = directory, .name = "mono.ogg"});

        const std::vector<float> stereo =
            make_sine({.left = 440.0, .right = 440.0});

        std::vector<float> mono(frames);

        for (std::size_t frame = 0; frame < frames; ++frame) {
            mono.at(frame) = stereo.at(frame * 2U);
        }

        audio::encode_ogg_mono(mono_ogg, {.samples = mono, .sample_rate = rate},
                               serial);

        const clip decoded_mono = decode(mono_ogg);
        REQUIRE(decoded_mono.sample_rate == rate);
        REQUIRE(decoded_mono.frame_count() >= frames - 4U);

        REQUIRE(correlation({.samples = decoded_mono.samples},
                            {.samples = mono}) > 0.9);

        const stereo_clip decoded_stereo =
            audio::decode_ogg_stereo(mono_ogg, 0);

        REQUIRE(decoded_stereo.sample_rate == rate);
        REQUIRE(decoded_stereo.frame_count() >= frames - 4U);

        REQUIRE(correlation({.samples = decoded_stereo.samples, .step = 2U},
                            {.samples = mono}) > 0.9);

        REQUIRE(
            correlation(
                {.samples = decoded_stereo.samples, .step = 2U, .offset = 1U},
                {.samples = mono}) > 0.9);

        const std::string silent =
            file::join({.directory = directory, .name = "silent.ogg"});

        const std::vector<float> quiet(frames, 0.0F);

        audio::encode_ogg_mono(silent, {.samples = quiet, .sample_rate = rate},
                               serial + 1U);

        const clip decoded_silence = decode(silent);
        REQUIRE(decoded_silence.sample_rate == rate);
        REQUIRE(decoded_silence.frame_count() >= frames - 4U);

        for (const float value : decoded_silence.samples) {
            REQUIRE(std::fabs(value) < 1e-3F);
        }
    }
}
