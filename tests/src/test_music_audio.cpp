#include "mano/engine/media/audio.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/engine/platform/file.h"
#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::media::audio_reference_rms;
using mano::engine::media::decode_mp3_stereo;
using mano::engine::media::decode_ogg_stereo;
using mano::engine::media::encode_mp3;
using mano::engine::media::encode_ogg;
using mano::engine::media::loudness_gain;
using mano::engine::media::music_playback_gain;
using mano::engine::media::ogg_loudness_gain;
using mano::engine::media::stereo_clip;

using mano::engine::platform::file::join;
using mano::engine::platform::file::write_text;

constexpr int ogg_test_rate = 48000;
constexpr std::size_t ogg_test_frames = 4096;

std::vector<float> make_stereo_sine() {
    std::vector<float> samples(ogg_test_frames * 2U);

    for (std::size_t frame = 0; frame < ogg_test_frames; ++frame) {
        const double seconds = static_cast<double>(frame) / ogg_test_rate;

        samples[frame * 2U] = static_cast<float>(
            0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * seconds));

        samples[frame * 2U + 1U] = static_cast<float>(
            0.5 * std::sin(2.0 * std::numbers::pi * 660.0 * seconds));
    }

    return samples;
}

double channel_correlation(const stereo_clip &decoded,
                           const std::vector<float> &source,
                           std::size_t channel) {
    const std::size_t count = std::min(decoded.frame_count(), ogg_test_frames);
    double product = 0.0;
    double decoded_energy = 0.0;
    double source_energy = 0.0;

    for (std::size_t frame = 0; frame < count; ++frame) {
        const double decoded_value = decoded.samples[frame * 2U + channel];
        const double source_value = source[frame * 2U + channel];

        product += decoded_value * source_value;
        decoded_energy += decoded_value * decoded_value;
        source_energy += source_value * source_value;
    }

    if (decoded_energy <= 0.0 || source_energy <= 0.0) {
        return 0.0;
    }

    return product / std::sqrt(decoded_energy * source_energy);
}

} // namespace

TEST_CASE("loudness_gain clamps quiet signals to sixteen", "[music_audio]") {
    const std::array<float, 4> samples{0.0001f, -0.0001f, 0.0001f, -0.0001f};

    REQUIRE(loudness_gain(samples.data(), samples.size()) <= 16.0f);
    REQUIRE(loudness_gain(samples.data(), samples.size()) == 16.0f);
}

TEST_CASE("loudness_gain clamps loud signals to 0.30", "[music_audio]") {
    const std::array<float, 4> samples{1.0f, 1.0f, 1.0f, 1.0f};

    REQUIRE(loudness_gain(samples.data(), samples.size()) >= 0.30f);

    REQUIRE(loudness_gain(samples.data(), samples.size()) ==
            Catch::Approx(0.30f));
}

TEST_CASE("loudness_gain maps a mid signal to the reference ratio",
          "[music_audio]") {
    const std::array<float, 4> samples{0.12f, -0.12f, 0.12f, -0.12f};

    REQUIRE(loudness_gain(samples.data(), samples.size()) ==
            Catch::Approx(audio_reference_rms / 0.12f).margin(1e-5f));
}

TEST_CASE("loudness_gain returns one for an empty input", "[music_audio]") {
    REQUIRE(loudness_gain(nullptr, 0U) == 1.0f);
}

TEST_CASE("music_playback_gain clamps volume to its usable range",
          "[music_audio]") {
    REQUIRE(music_playback_gain(2.0f, -0.5f) == 0.0f);
    REQUIRE(music_playback_gain(2.0f, 1.5f) == Catch::Approx(2.0f));
}

TEST_CASE("ogg encode and decode roundtrips a stereo sine clip",
          "[music_audio]") {
    const std::vector<float> source = make_stereo_sine();
    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = join(directory, "roundtrip.ogg");

    encode_ogg(path, source.data(), ogg_test_frames, ogg_test_rate);

    const stereo_clip decoded = decode_ogg_stereo(path, 0);

    REQUIRE(decoded.sample_rate == ogg_test_rate);
    REQUIRE(decoded.frame_count() >= ogg_test_frames - 4U);
    REQUIRE(decoded.frame_count() <= ogg_test_frames + 4U);
    REQUIRE(channel_correlation(decoded, source, 0U) > 0.9);
    REQUIRE(channel_correlation(decoded, source, 1U) > 0.9);

    double difference = 0.0;
    const std::size_t count = std::min(decoded.frame_count(), ogg_test_frames);

    for (std::size_t frame = 0; frame < count; ++frame) {
        difference += std::fabs(decoded.samples[frame * 2U] -
                                decoded.samples[frame * 2U + 1U]);
    }

    REQUIRE(difference / static_cast<double>(count) > 0.01);

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("ogg_loudness_gain matches the full clip gain", "[music_audio]") {
    const std::vector<float> source = make_stereo_sine();
    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = join(directory, "gain.ogg");

    encode_ogg(path, source.data(), ogg_test_frames, ogg_test_rate);

    const stereo_clip decoded = decode_ogg_stereo(path, 0);

    const float expected =
        loudness_gain(decoded.samples.data(), decoded.samples.size());

    REQUIRE(ogg_loudness_gain(path) == Catch::Approx(expected).margin(1e-5f));

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("mp3 conversion measures loudness from the final ogg",
          "[music_audio]") {
    std::vector<float> source(ogg_test_frames);

    for (std::size_t frame = 0; frame < ogg_test_frames; ++frame) {
        const double seconds = static_cast<double>(frame) / ogg_test_rate;

        source[frame] = static_cast<float>(
            0.4 * std::sin(2.0 * std::numbers::pi * 330.0 * seconds));
    }

    const std::string directory = mano::tests::make_temp_dir();
    const std::string mp3_path = join(directory, "source.mp3");
    const std::string ogg_path = join(directory, "converted.ogg");

    encode_mp3(mp3_path, source.data(), source.size(), ogg_test_rate);

    const stereo_clip decoded_mp3 = decode_mp3_stereo(mp3_path, ogg_test_rate);

    REQUIRE(decoded_mp3.frame_count() > 0U);

    encode_ogg(ogg_path, decoded_mp3.samples.data(), decoded_mp3.frame_count(),
               decoded_mp3.sample_rate);

    const stereo_clip decoded_ogg = decode_ogg_stereo(ogg_path, 0);

    const float expected =
        loudness_gain(decoded_ogg.samples.data(), decoded_ogg.samples.size());

    REQUIRE(ogg_loudness_gain(ogg_path) ==
            Catch::Approx(expected).margin(1e-5f));

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("mp3 encode and decode keeps the source loudness", "[music_audio]") {
    std::vector<float> source(ogg_test_frames);

    for (std::size_t frame = 0; frame < ogg_test_frames; ++frame) {
        const double seconds = static_cast<double>(frame) / ogg_test_rate;

        source[frame] = static_cast<float>(
            0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * seconds));
    }

    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = join(directory, "roundtrip.mp3");

    encode_mp3(path, source.data(), source.size(), ogg_test_rate);

    const stereo_clip decoded = decode_mp3_stereo(path, 0);

    REQUIRE(decoded.sample_rate == ogg_test_rate);
    REQUIRE(decoded.frame_count() > 0U);

    double energy = 0.0;

    for (std::size_t index = 0; index < decoded.samples.size(); ++index) {
        energy += static_cast<double>(decoded.samples[index]) *
                  static_cast<double>(decoded.samples[index]);
    }

    const double rms =
        std::sqrt(energy / static_cast<double>(decoded.samples.size()));

    // A sample scale mismatch in the encoder produced digitally silent files
    // while still returning a valid stream, so the roundtrip checks the level.
    REQUIRE(rms > 0.2);
    REQUIRE(rms < 0.6);

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("decode_ogg_stereo rejects a non-ogg file", "[music_audio]") {
    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = join(directory, "not_ogg.ogg");

    REQUIRE(write_text(path, "not an ogg stream"));
    REQUIRE_THROWS_AS(decode_ogg_stereo(path, 0), std::runtime_error);
    REQUIRE_THROWS_AS(ogg_loudness_gain(path), std::runtime_error);

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("decode_mp3_stereo rejects an ogg file", "[music_audio]") {
    const std::string directory = mano::tests::make_temp_dir();
    const std::string path = join(directory, "music.ogg");
    const std::vector<float> source = make_stereo_sine();

    encode_ogg(path, source.data(), ogg_test_frames, ogg_test_rate);
    REQUIRE_THROWS_AS(decode_mp3_stereo(path, 0), std::runtime_error);

    mano::tests::remove_temp_dir(directory);
}
