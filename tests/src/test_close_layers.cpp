#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/rules.h"
#include "manotete/game/ui/state.h"

TEST_CASE("close_layers consumes one navigation action", "[play]") {
    manotete::game::ui::play_state state;

    REQUIRE_FALSE(manotete::game::play::close_layers(state));

    state.history_open = true;

    REQUIRE(manotete::game::play::close_layers(state));
    REQUIRE_FALSE(manotete::game::play::close_layers(state));
}
