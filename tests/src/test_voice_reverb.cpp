#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numeric>
#include <optional>
#include <ranges>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/voice_reverb.h"
#include "manotete/game/play/voice_rules.h"

namespace {
using manotete::engine::media::reverb_send;
using manotete::engine::media::voice_acoustics;
using manotete::engine::media::voice_listener;
using manotete::engine::media::voice_pose;
using manotete::engine::media::voice_reverb;
using manotete::engine::media::wall_filter;
using manotete::game::play::pack_voice_context;
using manotete::game::play::select_reverb;
using manotete::game::play::unpack_voice_context;
using manotete::game::play::voice_acoustics_for;
using manotete::game::play::voice_context;
constexpr std::size_t reverb_rate = 48000;
constexpr std::size_t indoor_echo_delay = 3360U;

std::vector<float> render(voice_reverb &reverb, std::size_t frames) {
    std::vector<float> wet(frames);

    std::ranges::generate(wet, [&reverb] {
        float left = 0.0F;
        float right = 0.0F;
        reverb.frame({.left = &left, .right = &right});
        return left;
    });

    return wet;
}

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

        const std::vector<float> dry = render(reverb, reverb_rate / 10);
        REQUIRE(energy(dry, 0, dry.size()) == 0.0);
        reverb.send(1.0F, reverb_send::Wall, wall_state);
        reverb.send(1.0F, reverb_send::Indoor, indoor_state);
        const std::vector<float> before = render(reverb, reverb_rate / 4);
        REQUIRE(energy(before, 0, before.size()) > 0.0);
        reverb.reset();
        const std::vector<float> after = render(reverb, reverb_rate);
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
        const std::vector<float> quiet_wet = render(quiet, reverb_rate / 2);
        const double quiet_energy = energy(quiet_wet, 0, quiet_wet.size());
        const std::vector<float> loud_wet = render(loud, reverb_rate / 2);
        const double loud_energy = energy(loud_wet, 0, loud_wet.size());
        REQUIRE(loud_energy > quiet_energy * 15.9);
        REQUIRE(loud_energy < quiet_energy * 16.1);

        REQUIRE(energy(render(muted, reverb_rate / 2), 0, reverb_rate / 2) ==
                0.0);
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
        const std::vector<float> wall_wet = render(wall, reverb_rate);

        REQUIRE(energy(wall_wet, 0, reverb_rate / 4) >
                energy(wall_wet, reverb_rate / 4, reverb_rate * 3 / 4));

        const std::vector<float> both_wet = render(both, reverb_rate);

        REQUIRE(energy(both_wet, 0, indoor_echo_delay) ==
                energy(wall_wet, 0, indoor_echo_delay));

        const std::size_t later = indoor_echo_delay + 256U;

        REQUIRE(energy(both_wet, indoor_echo_delay, later) >
                energy(wall_wet, indoor_echo_delay, later) * 100.0);

        const std::vector<float> indoor_wet = render(indoor, reverb_rate);
        REQUIRE(energy(indoor_wet, 0, indoor_echo_delay) == 0.0);

        REQUIRE(energy(indoor_wet, reverb_rate * 3 / 4, reverb_rate) <
                energy(indoor_wet, indoor_echo_delay, indoor_echo_delay + 64U) *
                    1.0e-3);
    }
}

TEST_CASE("the voice rule chooses a send from two scenes", "[voice_reverb]") {
    SECTION("a voice in its own echoing scene goes indoor") {
        REQUIRE(select_reverb({0, false}, {0, true}) == reverb_send::Indoor);
    }

    SECTION("a voice through a wall keeps the speaking scene's echo") {
        REQUIRE(select_reverb({1, true}, {0, false}) ==
                reverb_send::WallIndoor);

        REQUIRE(select_reverb({1, false}, {0, true}) == reverb_send::Wall);
    }

    SECTION("an unknown scene on either side stays dry") {
        REQUIRE(select_reverb({std::nullopt, true}, {0, true}) ==
                reverb_send::Dry);

        REQUIRE(select_reverb({1, true}, {std::nullopt, true}) ==
                reverb_send::Dry);
    }

    SECTION("the packed token carries the unknown sentinel back") {
        const voice_context unknown = {
            .scene = std::nullopt,
            .indoor_echo = true,
        };

        const std::uint64_t packed = pack_voice_context(unknown);

        REQUIRE(unpack_voice_context(packed).scene == unknown.scene);
        REQUIRE(unpack_voice_context(packed).indoor_echo == true);
    }

    SECTION("a blocked voice loses its gains but not its scene") {
        const voice_pose source = {
            .position = {0.0F, 1.6F, 0.0F},
            .context = pack_voice_context({.scene = 1, .indoor_echo = false}),
        };

        const voice_listener listener = {
            .position = {0.0F, 0.0F, 0.0F},
            .context = pack_voice_context({.scene = 0, .indoor_echo = false}),
        };

        const voice_acoustics through_a_ceiling =
            voice_acoustics_for(source, listener);

        REQUIRE(through_a_ceiling.gains.left == 0.0F);
        REQUIRE(through_a_ceiling.gains.right == 0.0F);
        REQUIRE(through_a_ceiling.send == reverb_send::Wall);
    }
}
