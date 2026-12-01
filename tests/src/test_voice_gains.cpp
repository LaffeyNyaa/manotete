#include "mano/engine/media/audio.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

namespace {

using mano::engine::media::compute_voice_gains;
using mano::engine::media::voice_floor_blocked;
using mano::engine::media::voice_gains;

using position = std::array<float, 3>;

position make_position(float x, float y, float z) { return {x, y, z}; }

} // namespace

TEST_CASE("compute_voice_gains gives full equal-power gain at the listener",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    const voice_gains g = compute_voice_gains(listener, listener, 0.0f, 1.0f);

    REQUIRE(g.left == Catch::Approx(std::sqrt(0.5f)).margin(1e-6f));
    REQUIRE(g.right == Catch::Approx(std::sqrt(0.5f)).margin(1e-6f));
    REQUIRE(g.left == Catch::Approx(g.right).margin(1e-6f));
}

TEST_CASE("compute_voice_gains attenuates linearly with distance",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);
    const position source = make_position(0.0f, 0.0f, 2.5f);

    const voice_gains g = compute_voice_gains(source, listener, 0.0f, 1.0f);

    REQUIRE(g.left == Catch::Approx(0.5f * std::sqrt(0.5f)).margin(1e-6f));
    REQUIRE(g.right == Catch::Approx(0.5f * std::sqrt(0.5f)).margin(1e-6f));
}

TEST_CASE("compute_voice_gains is silent at and beyond the maximum distance",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("exactly five metres") {
        const voice_gains g = compute_voice_gains(
            make_position(5.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == Catch::Approx(0.0f));
        REQUIRE(g.right == Catch::Approx(0.0f));
    }

    SECTION("beyond five metres") {
        const voice_gains g = compute_voice_gains(
            make_position(8.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == Catch::Approx(0.0f));
        REQUIRE(g.right == Catch::Approx(0.0f));
    }
}

TEST_CASE("compute_voice_gains includes vertical separation in distance",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("one metre on the y axis attenuates linearly") {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, 1.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == Catch::Approx(0.8f * std::sqrt(0.5f)).margin(1e-6f));
        REQUIRE(g.right == Catch::Approx(0.8f * std::sqrt(0.5f)).margin(1e-6f));
    }
}

TEST_CASE("voice_floor_blocked sorts both positions into floors",
          "[voice_gains]") {
    SECTION("a position rounding up sits on the floor above") {
        REQUIRE(voice_floor_blocked(make_position(0.0f, 1.6f, 0.0f),
                                    make_position(0.0f, 1.4f, 0.0f)));
    }

    SECTION("positions rounding to one floor are not separated") {
        REQUIRE_FALSE(voice_floor_blocked(make_position(0.0f, 2.9f, 0.0f),
                                          make_position(0.0f, 2.1f, 0.0f)));
    }
}

TEST_CASE("compute_voice_gains returns silence across a floor",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("one floor above") {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, 3.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == 0.0f);
        REQUIRE(g.right == 0.0f);
    }

    SECTION("one floor below") {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, -3.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == 0.0f);
        REQUIRE(g.right == 0.0f);
    }

    SECTION("two floors above") {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, 6.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left == 0.0f);
        REQUIRE(g.right == 0.0f);
    }
}

TEST_CASE("compute_voice_gains keeps a voice on the listener's floor",
          "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("just inside the same floor stays audible") {
        const voice_gains g = compute_voice_gains(
            make_position(0.0f, 0.5f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left > 0.0f);
        REQUIRE(g.right > 0.0f);
    }

    SECTION("two positions above the ground floor stay audible") {
        const voice_gains g =
            compute_voice_gains(make_position(2.0f, 4.0f, 0.0f),
                                make_position(0.0f, 3.0f, 0.0f), 0.0f, 1.0f);

        REQUIRE(g.left > 0.0f);
        REQUIRE(g.right > 0.0f);
    }
}

TEST_CASE("compute_voice_gains scales with volume", "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    const voice_gains g = compute_voice_gains(listener, listener, 0.0f, 0.5f);

    REQUIRE(g.left == Catch::Approx(0.5f * std::sqrt(0.5f)).margin(1e-6f));
    REQUIRE(g.right == Catch::Approx(0.5f * std::sqrt(0.5f)).margin(1e-6f));
}

TEST_CASE("compute_voice_gains pans toward the source side", "[voice_gains]") {
    const position listener = make_position(0.0f, 0.0f, 0.0f);

    SECTION("source to the right favours the right channel") {
        const voice_gains g = compute_voice_gains(
            make_position(2.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.right > g.left);
    }

    SECTION("source to the left favours the left channel") {
        const voice_gains g = compute_voice_gains(
            make_position(-2.0f, 0.0f, 0.0f), listener, 0.0f, 1.0f);

        REQUIRE(g.left > g.right);
    }
}
