#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

#include "mano/engine/media/audio.h"
#include "mano/engine/media/audio_normalize.h"

#include "mano/game/ui/script_voice_rules.h"

namespace {

using mano::game::ui::script_voice::line_generatable;

constexpr std::string_view sample_text = "Hello";

using mano::engine::media::to_pcm16;

double float_rms(const std::vector<float> &samples) {
    double sum_squares = 0.0;

    for (const float value : samples) {
        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(sum_squares / static_cast<double>(samples.size()));
}

} // namespace

TEST_CASE("an eligible line is generatable", "[script_voice]") {
    REQUIRE(line_generatable(false, true, sample_text));

    REQUIRE(line_generatable(false, true, "  Hello\n"));
}

TEST_CASE("an already voiced line is not generatable", "[script_voice]") {
    REQUIRE_FALSE(line_generatable(true, true, sample_text));
}

TEST_CASE("a line whose speaker has no voice sample is not generatable",
          "[script_voice]") {
    REQUIRE_FALSE(line_generatable(false, false, sample_text));
}

TEST_CASE("a line without visible text is not generatable", "[script_voice]") {
    REQUIRE_FALSE(line_generatable(false, true, ""));

    REQUIRE_FALSE(line_generatable(false, true, " \t"));

    REQUIRE_FALSE(line_generatable(false, true, "\r\n\f\v"));
}

TEST_CASE("a quiet voice is boosted to the playback reference",
          "[script_voice]") {
    std::vector<std::int16_t> pcm16(4800U, 1638);

    const float gain =
        mano::engine::media::normalize_voice_clip(pcm16.data(), pcm16.size());

    REQUIRE(gain == Catch::Approx(4.8f).epsilon(0.01f));

    const float target = mano::engine::media::voice_target_rms;

    REQUIRE(mano::engine::media::pcm16_rms(pcm16.data(), pcm16.size()) ==
            Catch::Approx(target).epsilon(0.01f));

    std::vector<float> pcm(4800U, 0.05f);

    mano::engine::media::normalize_voice_clip(pcm.data(), pcm.size());

    REQUIRE(float_rms(pcm) == Catch::Approx(target).epsilon(0.01f));
}

TEST_CASE("a silent voice is left untouched", "[script_voice]") {
    std::vector<std::int16_t> pcm16(4800U, 0);

    REQUIRE(mano::engine::media::normalize_voice_clip(pcm16.data(),
                                                      pcm16.size()) == 1.0f);

    REQUIRE(pcm16 == std::vector<std::int16_t>(4800U, 0));

    std::vector<float> pcm(4800U, 0.0f);

    mano::engine::media::normalize_voice_clip(pcm.data(), pcm.size());

    REQUIRE(pcm == std::vector<float>(4800U, 0.0f));

    const float gate = mano::engine::media::voice_gate_rms;

    std::vector<float> gated(4800U, gate);

    mano::engine::media::normalize_voice_clip(gated.data(), gated.size());

    REQUIRE(gated == std::vector<float>(4800U, gate));
}

TEST_CASE("a loud imported voice clip is attenuated", "[script_voice]") {
    std::vector<float> pcm(4800U, 1.0f);

    mano::engine::media::normalize_voice_clip(pcm.data(), pcm.size());

    const float min_gain = mano::engine::media::voice_min_gain;

    REQUIRE(float_rms(pcm) == Catch::Approx(min_gain).epsilon(0.01f));
}

TEST_CASE("an imported voice clip past full scale is peak-limited",
          "[script_voice]") {
    std::vector<float> pcm(4800U, 0.05f);

    for (std::size_t index = 0; index < pcm.size(); index += 100U) {
        pcm[index] = 1.0f;
    }

    const double unclamped_gain =
        mano::engine::media::voice_target_rms / float_rms(pcm);

    REQUIRE(unclamped_gain > mano::engine::media::voice_clip_knee);

    mano::engine::media::normalize_voice_clip(pcm.data(), pcm.size());

    float peak = 0.0f;

    for (const float value : pcm) {
        peak = std::max(peak, std::fabs(value));
    }

    REQUIRE(peak == Catch::Approx(1.0f).margin(0.01f));
}

TEST_CASE("a decoded clip quantizes to the room's pcm16 form", "[audio]") {
    mano::engine::media::clip source;
    source.sample_rate = 24000;
    source.samples = {0.0f, 0.5f, -0.5f, 1.5f, -1.5f};

    const std::vector<std::int16_t> pcm = to_pcm16(source);

    REQUIRE(pcm == std::vector<std::int16_t>{0, 16383, -16383, 32767, -32767});
}

TEST_CASE("an empty clip yields no pcm16 samples", "[audio]") {
    REQUIRE(to_pcm16(mano::engine::media::clip{}).empty());
}
