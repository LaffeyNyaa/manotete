#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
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

double correlation(const stereo_clip &decoded,
                   const std::vector<float> &source) {
    const std::size_t count = std::min(decoded.frame_count(), frames);
    double product = 0.0;
    double decoded_energy = 0.0;
    double source_energy = 0.0;

    for (std::size_t frame = 0; frame < count; ++frame) {
        const double decoded_value = decoded.samples.at(frame * 2U);
        const double source_value = source.at(frame * 2U);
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
    const std::string directory = manotete::tests::make_temp_dir();

    const std::vector<float> source =
        make_sine({.left = 440.0, .right = 660.0});

    const std::string not_ogg =
        file::join({.directory = directory, .name = "not_ogg.ogg"});

    SECTION("ogg and mp3 round trips keep the source and its loudness") {
        const std::string ogg =
            file::join({.directory = directory, .name = "roundtrip.ogg"});

        const stereo_clip clip{.samples = source, .sample_rate = rate};

        encode_ogg(ogg, clip, serial);
        const stereo_clip decoded = decode_ogg_stereo(ogg, 0);
        REQUIRE(decoded.sample_rate == rate);
        REQUIRE(decoded.frame_count() >= frames - 4U);
        REQUIRE(correlation(decoded, source) > 0.9);

        const std::size_t count = std::min(decoded.frame_count(), frames);
        double difference = 0.0;

        for (std::size_t frame = 0; frame < count; ++frame) {
            difference += std::fabs(decoded.samples.at(frame * 2U) -
                                    decoded.samples.at((frame * 2U) + 1U));
        }

        REQUIRE(difference / static_cast<double>(count) > 0.01);

        const double plain =
            loudness_gain(decoded.samples.data(), decoded.samples.size());

        REQUIRE(ogg_loudness_gain(ogg) == Approx(plain).margin(1e-5F));

        REQUIRE(file::write_text(not_ogg, "not an ogg stream"));
        REQUIRE_THROWS_AS(decode_ogg_stereo(not_ogg, 0), std::runtime_error);
        REQUIRE_THROWS_AS(ogg_loudness_gain(not_ogg), std::runtime_error);

        const std::vector<float> mono =
            make_sine({.left = 440.0, .right = 440.0});

        const std::string mp3 =
            file::join({.directory = directory, .name = "roundtrip.mp3"});

        encode_mp3(mp3, mono.data(), frames, rate);
        const stereo_clip compressed = decode_mp3_stereo(mp3, 0);
        REQUIRE(compressed.sample_rate == rate);

        REQUIRE(loudness_gain(compressed.samples.data(),
                              compressed.samples.size()) > 0.9F);

        REQUIRE_THROWS_AS(decode_mp3_stereo(not_ogg, 0), std::runtime_error);
    }

    manotete::tests::remove_temp_dir(directory);
}
