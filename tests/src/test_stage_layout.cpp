#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/game/play/rules.h"

namespace {

using Catch::Approx;

using mano::game::play::standing_x;

} // namespace

TEST_CASE("standing positions follow the group size", "[play]") {
    REQUIRE(standing_x(0, 0) == Approx(0.5f));
    REQUIRE(standing_x(1, 0) == Approx(0.5f));
    REQUIRE(standing_x(1, 2) == Approx(0.5f));

    REQUIRE(standing_x(2, 0) == Approx(0.25f));
    REQUIRE(standing_x(2, 1) == Approx(0.75f));

    REQUIRE(standing_x(3, 0) == Approx(0.15f));
    REQUIRE(standing_x(3, 1) == Approx(0.5f));
    REQUIRE(standing_x(3, 2) == Approx(0.85f));
}
