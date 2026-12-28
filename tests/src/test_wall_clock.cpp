#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/ui/recording_wall_clock.h"

TEST_CASE("wall clock stamps stay exact across their memo", "[recording]") {
    const std::int64_t stamp_ms = 1700000000123;

    const std::string first =
        manotete::game::ui::recording_wall_clock::instance().text(stamp_ms);

    REQUIRE(first == manotete::game::ui::recording_wall_clock::instance().text(
                         stamp_ms));

    REQUIRE(first.size() == 16);
    REQUIRE(first.at(4) == '-');
    REQUIRE(first.at(7) == '-');
    REQUIRE(first.at(10) == ' ');
    REQUIRE(first.at(13) == ':');

    // The memo clears itself when the budget runs out; the rows repeat their
    // handful of stamps every frame, so a cleared memo must answer identically
    // instead of drifting.
    SECTION("a stream beyond the memo budget still answers exactly") {
        std::string earliest;

        for (int minute = 0; minute < 1200; ++minute) {
            earliest =
                manotete::game::ui::recording_wall_clock::instance().text(
                    stamp_ms - (static_cast<std::int64_t>(minute) * 60000LL));
        }

        REQUIRE(manotete::game::ui::recording_wall_clock::instance().text(
                    stamp_ms) == first);

        REQUIRE(manotete::game::ui::recording_wall_clock::instance().text(
                    stamp_ms - (1199LL * 60000LL)) == earliest);
    }
}
