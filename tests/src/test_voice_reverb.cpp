#include "mano/engine/media/reverb.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using mano::engine::media::reverb_send;
using mano::engine::media::voice_reverb;
using mano::engine::media::wall_filter;

constexpr std::size_t reverb_rate = 48000;
constexpr std::size_t indoor_echo_delay = 3360U;

float frame_wet(voice_reverb &reverb) {
    float left = 0.0f;
    float right = 0.0f;
    reverb.frame(left, right);
    return left;
}

std::vector<float> render(voice_reverb &reverb, std::size_t frames) {
    std::vector<float> wet(frames);

    for (std::size_t frame = 0; frame < frames; ++frame) {
        wet[frame] = frame_wet(reverb);
    }

    return wet;
}

double window_energy(const std::vector<float> &wet, std::size_t begin,
                     std::size_t end) {
    double energy = 0.0;

    for (std::size_t index = begin; index < end; ++index) {
        const double sample = static_cast<double>(wet[index]);

        energy += sample * sample;
    }

    return energy;
}

std::size_t first_nonzero(const std::vector<float> &wet) {
    for (std::size_t index = 0; index < wet.size(); ++index) {
        if (wet[index] != 0.0f) {
            return index;
        }
    }

    return wet.size();
}

bool all_finite(const std::vector<float> &wet) {
    return std::all_of(wet.begin(), wet.end(),
                       [](float sample) { return std::isfinite(sample); });
}

} // namespace

TEST_CASE("dry sends pass through bit-exactly and leave no wet tail",
          "[voice_reverb]") {
    voice_reverb reverb;
    wall_filter filter;

    const std::array<float, 6> samples{0.0f,  0.25f, -0.5f,
                                       0.75f, -1.0f, 0.125f};

    for (float sample : samples) {
        REQUIRE(reverb.send(sample, reverb_send::Dry, filter) == sample);
    }

    REQUIRE(filter.state == 0.0f);

    const std::vector<float> wet = render(reverb, reverb_rate / 10);

    REQUIRE(window_energy(wet, 0, wet.size()) == 0.0);
}

TEST_CASE("wet gain scales only the echo and preserves the dry sample",
          "[voice_reverb]") {
    voice_reverb full_reverb;
    voice_reverb quiet_reverb;
    wall_filter full_filter;
    wall_filter quiet_filter;

    REQUIRE(full_reverb.send(0.75f, reverb_send::Indoor, full_filter) == 0.75f);

    REQUIRE(quiet_reverb.send(0.75f, reverb_send::Indoor, quiet_filter,
                              0.25f) == 0.75f);

    const std::vector<float> full_wet = render(full_reverb, reverb_rate / 2);
    const std::vector<float> quiet_wet = render(quiet_reverb, reverb_rate / 2);

    REQUIRE(window_energy(full_wet, 0, full_wet.size()) >
            window_energy(quiet_wet, 0, quiet_wet.size()) * 15.9f);

    REQUIRE(window_energy(full_wet, 0, full_wet.size()) <
            window_energy(quiet_wet, 0, quiet_wet.size()) * 16.1f);

    voice_reverb muted_reverb;
    wall_filter muted_filter;

    REQUIRE(muted_reverb.send(0.75f, reverb_send::Indoor, muted_filter, 0.0f) ==
            0.75f);

    const std::vector<float> muted_wet = render(muted_reverb, reverb_rate / 2);

    REQUIRE(window_energy(muted_wet, 0, muted_wet.size()) == 0.0);
}

TEST_CASE("a wall impulse is muffled and rings a long tail", "[voice_reverb]") {
    voice_reverb dry_reverb;
    wall_filter dry_filter;
    const float unmuffled = dry_reverb.send(1.0f, reverb_send::Dry, dry_filter);

    voice_reverb reverb;
    wall_filter filter;
    const float direct = reverb.send(1.0f, reverb_send::Wall, filter);

    REQUIRE(std::fabs(direct) < std::fabs(unmuffled));
    REQUIRE(std::fabs(direct) > 0.0f);

    float left = 0.0f;
    float right = 0.0f;
    reverb.frame(left, right);
    REQUIRE(left == right);
    REQUIRE(left == 0.0f);

    const std::vector<float> wet = render(reverb, reverb_rate);

    REQUIRE(all_finite(wet));
    REQUIRE(first_nonzero(wet) > 0);

    const double early = window_energy(wet, 0, reverb_rate / 4);

    const double late =
        window_energy(wet, reverb_rate / 4, reverb_rate * 3 / 4);

    REQUIRE(early > 0.0);
    REQUIRE(late > 0.0);
    REQUIRE(late < early);
}

TEST_CASE("an indoor echo is delayed clearly after the dry voice",
          "[voice_reverb]") {
    voice_reverb wall_reverb;
    wall_filter wall_state;

    const float wall_direct =
        wall_reverb.send(1.0f, reverb_send::Wall, wall_state);

    REQUIRE(std::fabs(wall_direct) < 1.0f);

    const std::vector<float> wall_wet = render(wall_reverb, reverb_rate);

    voice_reverb indoor_reverb;
    wall_filter indoor_state;

    REQUIRE(indoor_reverb.send(1.0f, reverb_send::Indoor, indoor_state) ==
            1.0f);

    REQUIRE(indoor_state.state == 0.0f);

    const std::vector<float> indoor_wet = render(indoor_reverb, reverb_rate);

    REQUIRE(all_finite(wall_wet));
    REQUIRE(all_finite(indoor_wet));

    REQUIRE(first_nonzero(wall_wet) < indoor_echo_delay);
    REQUIRE(window_energy(indoor_wet, 0, indoor_echo_delay) == 0.0);
    REQUIRE(first_nonzero(indoor_wet) == indoor_echo_delay);

    REQUIRE(window_energy(indoor_wet, indoor_echo_delay, reverb_rate / 4) >
            0.0);

    const double late =
        window_energy(indoor_wet, reverb_rate * 3 / 4, reverb_rate);

    REQUIRE(late < window_energy(indoor_wet, indoor_echo_delay,
                                 indoor_echo_delay + 64U) *
                       1.0e-3);
}

TEST_CASE("a wall voice from an echoing room keeps the muffle and its echo",
          "[voice_reverb]") {
    voice_reverb wall_reverb;
    voice_reverb both_reverb;
    wall_filter wall_state;
    wall_filter both_state;

    const std::array<float, 6> samples{0.0f,  0.25f, -0.5f,
                                       0.75f, -1.0f, 0.125f};

    for (float sample : samples) {
        const float wall_dry =
            wall_reverb.send(sample, reverb_send::Wall, wall_state);

        const float both_dry =
            both_reverb.send(sample, reverb_send::WallIndoor, both_state);

        REQUIRE(both_dry == wall_dry);
        REQUIRE(both_state.state == wall_state.state);
    }

    const std::vector<float> wall_wet = render(wall_reverb, reverb_rate);
    const std::vector<float> both_wet = render(both_reverb, reverb_rate);

    REQUIRE(all_finite(both_wet));

    REQUIRE(window_energy(both_wet, 0, indoor_echo_delay) ==
            window_energy(wall_wet, 0, indoor_echo_delay));

    REQUIRE(
        window_energy(both_wet, indoor_echo_delay, indoor_echo_delay + 256U) >
        window_energy(wall_wet, indoor_echo_delay, indoor_echo_delay + 256U) *
            100.0f);
}

TEST_CASE("reset clears every reverb tail", "[voice_reverb]") {
    voice_reverb reverb;
    wall_filter wall_state;
    wall_filter indoor_state;

    reverb.send(1.0f, reverb_send::Wall, wall_state);
    reverb.send(1.0f, reverb_send::Indoor, indoor_state);

    const std::vector<float> before = render(reverb, reverb_rate / 4);

    REQUIRE(window_energy(before, 0, before.size()) > 0.0);

    reverb.reset();

    const std::vector<float> after = render(reverb, reverb_rate);

    REQUIRE(window_energy(after, 0, after.size()) == 0.0);
}

TEST_CASE("a loud broadband input stays finite and bounded", "[voice_reverb]") {
    voice_reverb reverb;
    wall_filter wall_state;
    wall_filter indoor_state;
    wall_filter dry_state;

    std::uint32_t noise = 0x12345678U;
    double peak = 0.0;
    bool finite = true;

    for (std::size_t frame = 0; frame < reverb_rate; ++frame) {
        noise = noise * 1664525U + 1013904223U;

        const float sample = static_cast<float>(noise >> 8) / 8388607.5f - 1.0f;

        reverb.send(sample, reverb_send::Wall, wall_state);
        reverb.send(sample, reverb_send::Indoor, indoor_state);
        reverb.send(sample, reverb_send::Dry, dry_state);

        float left = 0.0f;
        float right = 0.0f;
        reverb.frame(left, right);

        if (!std::isfinite(left) || !std::isfinite(right)) {
            finite = false;
        }

        peak = std::max(peak, std::fabs(static_cast<double>(left)));
    }

    REQUIRE(finite);
    REQUIRE(peak < 4.0);

    const std::vector<float> tail = render(reverb, reverb_rate / 2);

    REQUIRE(all_finite(tail));

    const double early_tail = window_energy(tail, 0, reverb_rate / 10);

    const double late_tail =
        window_energy(tail, reverb_rate * 2 / 5, reverb_rate / 2);

    REQUIRE(late_tail < early_tail);
}
