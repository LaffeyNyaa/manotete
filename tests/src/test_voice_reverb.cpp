#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <numeric>
#include <ranges>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/voice_reverb.h"

namespace {
using manotete::engine::media::reverb_send;
using manotete::engine::media::voice_reverb;
using manotete::engine::media::wall_filter;

constexpr std::size_t reverb_rate = 48000;
constexpr std::size_t indoor_echo_delay = 3360U;

class reverb_fixture {
  public:
    static std::vector<float> render(voice_reverb &reverb, std::size_t frames) {
        std::vector<float> wet(frames);

        std::ranges::generate(wet, [&reverb] {
            float left = 0.0F;
            float right = 0.0F;
            reverb.frame({.left = &left, .right = &right});
            return left;
        });

        return wet;
    }
};

double energy(const std::vector<float> &wet, std::size_t begin,
              std::size_t end) {
    // Explicit difference_type: size_t must not narrow silently into it.
    const auto offset = [](std::size_t index) {
        return static_cast<std::ptrdiff_t>(index);
    };

    return std::transform_reduce(
        wet.begin() + offset(begin), wet.begin() + offset(end), 0.0,
        std::plus{},
        [](float sample) { return static_cast<double>(sample) * sample; });
}
} // namespace

TEST_CASE("reverb sends, tails and the indoor echo", "[voice_reverb]") {
    const std::array samples{0.0F, 0.25F, -0.5F, 0.75F, -1.0F, 0.125F};

    SECTION("a dry send and a reset leave no wet tail") {
        voice_reverb reverb;
        wall_filter filter;
        wall_filter wall_state;
        wall_filter indoor_state;

        for (const float sample : samples) {
            REQUIRE(reverb.send(sample, reverb_send::Dry, filter) == sample);
        }

        const std::vector<float> dry =
            reverb_fixture::render(reverb, reverb_rate / 10);

        REQUIRE(energy(dry, 0, dry.size()) == 0.0);
        reverb.send(1.0F, reverb_send::Wall, wall_state);
        reverb.send(1.0F, reverb_send::Indoor, indoor_state);

        const std::vector<float> before =
            reverb_fixture::render(reverb, reverb_rate / 4);

        REQUIRE(energy(before, 0, before.size()) > 0.0);
        reverb.reset();

        const std::vector<float> after =
            reverb_fixture::render(reverb, reverb_rate);

        REQUIRE(energy(after, 0, after.size()) == 0.0);
    }

    SECTION("the wet gain scales the echo but never the dry sample") {
        voice_reverb loud;
        voice_reverb quiet;
        voice_reverb muted;
        wall_filter loud_filter;
        wall_filter quiet_filter;
        wall_filter muted_filter;
        const auto kind = reverb_send::Indoor;
        REQUIRE(loud.send(0.75F, kind, loud_filter) == 0.75F);
        REQUIRE(quiet.send(0.75F, kind, quiet_filter, 0.25F) == 0.75F);
        REQUIRE(muted.send(0.75F, kind, muted_filter, 0.0F) == 0.75F);

        const std::vector<float> quiet_wet =
            reverb_fixture::render(quiet, reverb_rate / 2);

        const double quiet_energy = energy(quiet_wet, 0, quiet_wet.size());

        const std::vector<float> loud_wet =
            reverb_fixture::render(loud, reverb_rate / 2);

        const double loud_energy = energy(loud_wet, 0, loud_wet.size());
        REQUIRE(loud_energy > quiet_energy * 15.9);
        REQUIRE(loud_energy < quiet_energy * 16.1);

        REQUIRE(energy(reverb_fixture::render(muted, reverb_rate / 2), 0,
                       reverb_rate / 2) == 0.0);
    }

    SECTION("a wall voice is muffled and the indoor echo waits its delay") {
        voice_reverb wall;
        voice_reverb both;
        voice_reverb indoor;
        wall_filter wall_state;
        wall_filter both_state;
        wall_filter indoor_state;

        for (const float sample : samples) {
            REQUIRE(both.send(sample, reverb_send::WallIndoor, both_state) ==
                    wall.send(sample, reverb_send::Wall, wall_state));
        }

        REQUIRE(indoor.send(1.0F, reverb_send::Indoor, indoor_state) == 1.0F);

        const std::vector<float> wall_wet =
            reverb_fixture::render(wall, reverb_rate);

        REQUIRE(energy(wall_wet, 0, reverb_rate / 4) >
                energy(wall_wet, reverb_rate / 4, reverb_rate * 3 / 4));

        const std::vector<float> both_wet =
            reverb_fixture::render(both, reverb_rate);

        REQUIRE(energy(both_wet, 0, indoor_echo_delay) ==
                energy(wall_wet, 0, indoor_echo_delay));

        const std::size_t later = indoor_echo_delay + 256U;

        REQUIRE(energy(both_wet, indoor_echo_delay, later) >
                energy(wall_wet, indoor_echo_delay, later) * 100.0);

        const std::vector<float> indoor_wet =
            reverb_fixture::render(indoor, reverb_rate);

        REQUIRE(energy(indoor_wet, 0, indoor_echo_delay) == 0.0);

        REQUIRE(energy(indoor_wet, reverb_rate * 3 / 4, reverb_rate) <
                energy(indoor_wet, indoor_echo_delay, indoor_echo_delay + 64U) *
                    1.0e-3);
    }
}
