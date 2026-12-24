#include <cstddef>
#include <cstdint>

#include <SDL3/SDL.h>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_area_session.h"
#include "manotete/tests/test_text_area_fixture.h"

namespace {
namespace ui = manotete::engine::ui;
using manotete::tests::text_area_fixture;
} // namespace

TEST_CASE("text area keys edit, move and focus the buffer", "[ui][text_area]") {
    SECTION("keys reach the buffer only while the area holds focus") {
        text_area_fixture area;
        area.session.focused = false;
        area.frame.keys().set_text_input("typed");
        area.editor.handle_keys();

        REQUIRE(area.text == "start");
        REQUIRE_FALSE(area.session.result.focused);

        area.session.focused = true;
        area.frame.keys().set_composition("candidate");
        area.frame.keys().clear_text_input();
        area.frame.keys().set_keys({ui::key_event{.keycode = SDLK_BACKSPACE}});
        area.editor.handle_keys();

        REQUIRE(area.text == "start");
        REQUIRE(area.session.result.focused);

        area.frame.keys().set_composition("");
        area.frame.keys().clear_keys();
        area.frame.keys().set_text_input("typed");
        area.editor.handle_keys();

        REQUIRE(area.text == "starttyped");
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.caret == 10);
    }

    SECTION("a commit lands even while the composition is still open") {
        // Only finished text reaches `text_input`, so a candidate confirmed in
        // the same frame the next composition starts must not be dropped
        // together with the keys the input method owns.
        text_area_fixture area;
        area.frame.keys().set_composition("ni");
        area.frame.keys().set_text_input("你");
        area.frame.keys().set_keys({ui::key_event{.keycode = SDLK_BACKSPACE}});
        area.editor.handle_keys();

        REQUIRE(area.text == "start你");
        REQUIRE(area.frame.keys().text_input().empty());
        REQUIRE(area.state.caret == 8);
        REQUIRE(area.state.undo.size() == 1);
    }

    SECTION("typed text loses its carriage returns before the edit") {
        text_area_fixture area;
        area.frame.keys().set_text_input("hi\r\n");
        area.editor.handle_keys();

        REQUIRE(area.text == "starthi\n");
        REQUIRE(area.frame.keys().text_input().empty());
        REQUIRE(area.state.caret == 8);
    }

    SECTION("backspace and delete erase one code point each side") {
        text_area_fixture area("a你b");
        area.state.caret = 1;
        area.state.anchor = 1;

        area.press(SDLK_DELETE);

        REQUIRE(area.text == "ab");
        REQUIRE(area.state.caret == 1);

        area.press(SDLK_BACKSPACE);

        REQUIRE(area.text == "b");
        REQUIRE(area.state.caret == 0);

        area.press(SDLK_BACKSPACE);

        REQUIRE(area.text == "b");
        REQUIRE(area.state.undo.size() == 2);
    }

    SECTION("control arrows jump to the next logical line") {
        text_area_fixture area("first\nsecond\nthird");
        constexpr std::uint16_t control = SDL_KMOD_CTRL;
        constexpr std::uint16_t shifted = SDL_KMOD_CTRL | SDL_KMOD_SHIFT;

        area.state.caret = 6;
        area.press(SDLK_LEFT, control);
        REQUIRE(area.state.caret == 0);
        REQUIRE(area.state.anchor == 0);

        area.state.caret = 7;
        area.press(SDLK_LEFT, control);
        REQUIRE(area.state.caret == 6);

        area.state.caret = 5;
        area.press(SDLK_RIGHT, control);
        REQUIRE(area.state.caret == 12);

        area.state.caret = 13;
        // A caret the test moves by hand keeps the anchor the last jump folded
        // it to, so an extending move needs both ends placed.
        area.state.anchor = 13;
        area.press(SDLK_RIGHT, shifted);
        REQUIRE(area.state.caret == 18);
        REQUIRE(area.state.anchor == 13);

        area.press(SDLK_HOME, control);
        REQUIRE(area.state.caret == 0);
        REQUIRE(area.state.anchor == 0);

        area.press(SDLK_END, control);
        REQUIRE(area.state.caret == area.text.size());
    }

    SECTION("enter splits a line and the commands select, undo and redo") {
        text_area_fixture area;

        area.press(SDLK_RETURN);
        REQUIRE(area.text == "start\n");

        area.press(SDLK_KP_ENTER);
        REQUIRE(area.text == "start\n\n");
        REQUIRE(area.state.undo.size() == 2);

        area.press(SDLK_A, SDL_KMOD_CTRL);
        REQUIRE(area.state.anchor == 0);
        REQUIRE(area.state.caret == area.text.size());

        area.press(SDLK_Z, SDL_KMOD_CTRL);
        REQUIRE(area.text == "start\n");

        area.press(SDLK_Y, SDL_KMOD_CTRL);
        REQUIRE(area.text == "start\n\n");
    }
}
