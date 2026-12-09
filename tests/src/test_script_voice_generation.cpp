#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/ui/script_voice_rules.h"

namespace {

using manotete::engine::media::clip;
using manotete::engine::media::normalize_voice_clip;
using manotete::engine::media::pcm16_rms;
using manotete::engine::media::to_pcm16;
using manotete::engine::media::voice_clip_knee;
using manotete::engine::media::voice_gate_rms;
using manotete::engine::media::voice_min_gain;
using manotete::engine::media::voice_target_rms;
using manotete::game::ui::script_voice::line_generatable;

constexpr std::string_view sample_text = "Hello";

double float_rms(const std::vector<float> &samples) {
    double sum_squares = 0.0;

    for (const float value : samples) {
        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(sum_squares / static_cast<double>(samples.size()));
}

} // namespace

TEST_CASE("a line is generatable only with speech, a voice sample and text",
          "[script_voice]") {
    REQUIRE(line_generatable(false, true, sample_text));
    REQUIRE(line_generatable(false, true, "  Hello\n"));
    REQUIRE_FALSE(line_generatable(true, true, sample_text));
    REQUIRE_FALSE(line_generatable(false, false, sample_text));
    REQUIRE_FALSE(line_generatable(false, true, ""));
    REQUIRE_FALSE(line_generatable(false, true, " \t"));
    REQUIRE_FALSE(line_generatable(false, true, "\r\n\f\v"));
}

TEST_CASE("voice clips normalize to the playback reference", "[script_voice]") {
    std::vector<std::int16_t> quiet16(4800U, 1638);

    REQUIRE(normalize_voice_clip(quiet16.data(), quiet16.size()) ==
            Catch::Approx(4.8f).epsilon(0.01f));

    REQUIRE(pcm16_rms(quiet16.data(), quiet16.size()) ==
            Catch::Approx(voice_target_rms).epsilon(0.01f));

    std::vector<float> quiet(4800U, 0.05f);
    normalize_voice_clip(quiet.data(), quiet.size());
    REQUIRE(float_rms(quiet) == Catch::Approx(voice_target_rms).epsilon(0.01f));

    std::vector<std::int16_t> silent16(4800U, 0);
    REQUIRE(normalize_voice_clip(silent16.data(), silent16.size()) == 1.0f);
    REQUIRE(silent16 == std::vector<std::int16_t>(4800U, 0));
    std::vector<float> silent(4800U, 0.0f);
    normalize_voice_clip(silent.data(), silent.size());
    REQUIRE(silent == std::vector<float>(4800U, 0.0f));
    std::vector<float> gated(4800U, voice_gate_rms);
    normalize_voice_clip(gated.data(), gated.size());
    REQUIRE(gated == std::vector<float>(4800U, voice_gate_rms));

    std::vector<float> loud(4800U, 1.0f);
    normalize_voice_clip(loud.data(), loud.size());
    REQUIRE(float_rms(loud) == Catch::Approx(voice_min_gain).epsilon(0.01f));

    std::vector<float> peaked(4800U, 0.05f);

    for (std::size_t index = 0; index < peaked.size(); index += 100U) {
        peaked[index] = 1.0f;
    }

    REQUIRE(voice_target_rms / float_rms(peaked) > voice_clip_knee);
    normalize_voice_clip(peaked.data(), peaked.size());
    float peak = 0.0f;

    for (const float value : peaked) {
        peak = std::max(peak, std::fabs(value));
    }

    REQUIRE(peak == Catch::Approx(1.0f).margin(0.01f));
}

TEST_CASE("a decoded clip quantizes to the room's pcm16 form", "[audio]") {
    clip source;
    source.sample_rate = 24000;
    source.samples = {0.0f, 0.5f, -0.5f, 1.5f, -1.5f};

    REQUIRE(to_pcm16(source) ==
            std::vector<std::int16_t>{0, 16383, -16383, 32767, -32767});

    REQUIRE(to_pcm16(clip{}).empty());
}
