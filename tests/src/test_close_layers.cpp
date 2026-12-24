#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/rules.h"
#include "manotete/game/ui/state.h"

TEST_CASE("close_layers consumes one navigation action", "[play]") {
    manotete::game::ui::play_view state;

    REQUIRE_FALSE(state.close_layers());

    state.history_open() = true;

    REQUIRE(state.close_layers());
    REQUIRE_FALSE(state.close_layers());
}
