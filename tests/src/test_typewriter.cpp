#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/game/ui/dialogue.h"

namespace {

using Catch::Approx;

using mano::game::ui::dialogue_typing_speed;
using mano::game::ui::typewriter;

} // namespace

TEST_CASE("typewriter reveals at the shared speed") {
    typewriter typer;
    typer.reset(4);

    REQUIRE(typer.length == 4);
    REQUIRE_FALSE(typer.complete());

    typer.advance(0.5f / dialogue_typing_speed);

    REQUIRE(typer.shown == Approx(0.5f));
    REQUIRE_FALSE(typer.complete());

    typer.advance(10.0f);

    REQUIRE(typer.shown == Approx(4.0f));
    REQUIRE(typer.complete());
}
