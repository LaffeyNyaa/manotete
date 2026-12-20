#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/ui/script_voice_rules.h"

namespace {
using namespace manotete::engine::media;
using manotete::game::ui::script_voice::line_generatable;
using manotete::game::ui::script_voice::voice_rule_flags;

constexpr std::string_view sample_text = "Hello";

constexpr voice_rule_flags quiet_line{
    .has_voice = false,
    .speaker_has_sample = true,
};

constexpr voice_rule_flags missing_voice{
    .has_voice = false,
    .speaker_has_sample = false,
};

constexpr voice_rule_flags silent_line{
    .has_voice = true,
    .speaker_has_sample = true,
};

double float_rms(const std::vector<float> &samples) {
    double sum_squares = 0.0;

    for (const float value : samples) {
        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(sum_squares / static_cast<double>(samples.size()));
}
} // namespace

TEST_CASE("script voices generate, normalize and quantize", "[script_voice]") {
    SECTION("a line is generatable only with speech, voice and text") {
        REQUIRE(line_generatable(quiet_line, sample_text));
        REQUIRE(line_generatable(quiet_line, "  Hello\n"));
        REQUIRE_FALSE(line_generatable(silent_line, sample_text));
        REQUIRE_FALSE(line_generatable(missing_voice, sample_text));
        REQUIRE_FALSE(line_generatable(quiet_line, " \t\r\n"));
    }

    SECTION("voice clips normalize to the playback reference") {
        std::vector<std::int16_t> quiet16(4800U, 1638);

        REQUIRE(normalize_voice_clip(quiet16.data(), quiet16.size()) ==
                Catch::Approx(4.8F).epsilon(0.01F));

        REQUIRE(pcm16_rms(quiet16.data(), quiet16.size()) ==
                Catch::Approx(voice_target_rms).epsilon(0.01F));

        std::vector<float> quiet(4800U, 0.05F);
        normalize_voice_clip(quiet.data(), quiet.size());

        REQUIRE(float_rms(quiet) ==
                Catch::Approx(voice_target_rms).epsilon(0.01F));

        std::vector<float> silent(4800U, 0.0F);
        normalize_voice_clip(silent.data(), silent.size());
        REQUIRE(float_rms(silent) == 0.0);

        std::vector<float> loud(4800U, 1.0F);
        normalize_voice_clip(loud.data(), loud.size());

        REQUIRE(float_rms(loud) ==
                Catch::Approx(voice_min_gain).epsilon(0.01F));

        std::vector<float> peaked(4800U, 0.05F);

        for (std::size_t index = 0; index < peaked.size(); index += 100U) {
            peaked.at(index) = 1.0F;
        }

        normalize_voice_clip(peaked.data(), peaked.size());
        float peak = 0.0F;

        for (const float value : peaked) {
            peak = std::max(peak, std::fabs(value));
        }

        REQUIRE(peak == Catch::Approx(1.0F).margin(0.01F));
    }

    SECTION("a decoded clip quantizes to the room's pcm16 form") {
        clip source;
        source.sample_rate = 24000;
        source.samples = {0.0F, 0.5F, -0.5F, 1.5F, -1.5F};

        REQUIRE(to_pcm16(source) ==
                std::vector<std::int16_t>{0, 16383, -16383, 32767, -32767});

        REQUIRE(to_pcm16(clip{}).empty());
    }
}
