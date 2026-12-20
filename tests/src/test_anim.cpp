#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/anim.h"

namespace {
using manotete::engine::core::approach;
using manotete::engine::core::ease;
} // namespace

TEST_CASE("approach and ease converge without overshooting", "[core]") {
    SECTION("one step never passes the target") {
        REQUIRE(approach(0.0F, {10.0F, 2.0F}, 0.5F) == Catch::Approx(1.0F));
        REQUIRE(approach(0.0F, {10.0F, 2.0F}, 100.0F) == 10.0F);
        REQUIRE(approach(10.0F, {0.0F, 2.0F}, 100.0F) == 0.0F);
        REQUIRE(approach(5.0F, {9.0F, 100.0F}, 0.0F) == 5.0F);
    }

    SECTION("approach lands on the target") {
        float value = -3.0F;
        bool monotonic = true;

        for (int step = 0; step < 100 && value != 7.5F; ++step) {
            const float next =
                approach(value, {.target = 7.5F, .speed = 60.0F}, 0.016F);

            monotonic = monotonic && next >= value && next <= 7.5F;
            value = next;
        }

        REQUIRE(monotonic);
        REQUIRE(value == 7.5F);
    }

    SECTION("a zero step leaves the eased value where it is") {
        REQUIRE(
            ease(3.0F, {.target = 10.0F, .delta_time = 0.0F, .rate = 5.0F}) ==
            3.0F);
    }

    SECTION("ease lands on the target") {
        float value = 0.0F;
        bool monotonic = true;

        for (int step = 0; step < 500 && value != 1.0F; ++step) {
            const float next = ease(
                value, {.target = 1.0F, .delta_time = 0.016F, .rate = 4.0F});

            monotonic = monotonic && next >= value && next <= 1.0F;
            value = next;
        }

        REQUIRE(monotonic);
        REQUIRE(value == 1.0F);
    }
}
