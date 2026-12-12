#include <cstddef>
#include <string>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/state.h"

namespace {
using manotete::engine::ui::caret_opacity;
using manotete::engine::ui::caret_restart;
using manotete::engine::ui::frame_state;
using manotete::engine::ui::text_charset;
using manotete::engine::ui::text_insert;
using manotete::engine::ui::widget_state;
using manotete::game::play::close_layers;
using manotete::game::ui::play_state;

constexpr text_charset digits = text_charset::Digits;
constexpr text_charset any = text_charset::Any;
} // namespace

TEST_CASE("text_insert replaces the selection and filters the incoming text",
          "[ui]") {
    SECTION("a replace and a filtered paste") {
        std::string text = "13131";
        std::size_t caret = text.size();
        std::size_t anchor = 0;
        REQUIRE(text_insert(text, caret, anchor, "9", 5, digits));
        REQUIRE(text == "9");
        REQUIRE(caret == 1);
        REQUIRE(anchor == 1);

        text = "12";
        caret = 2;
        anchor = 2;

        REQUIRE(text_insert(text, caret, anchor, "1:3\n7 ", 0, digits));

        REQUIRE(text == "12137");
    }

    SECTION("free text keeps a newline and an over-limit insert is refused") {
        std::string text = "oneline";
        std::size_t caret = 3;
        std::size_t anchor = 4;

        REQUIRE(text_insert(text, caret, anchor, "\n", 64, any));

        REQUIRE(text == "one\nine");

        text = "123";
        caret = 3;
        anchor = 0;

        REQUIRE_FALSE(text_insert(text, caret, anchor, "4567", 3, digits));

        REQUIRE(text == "123");

        REQUIRE(text_insert(text, caret, anchor, "45", 3, digits));
        REQUIRE(text == "45");
        REQUIRE(caret == 2);
    }
}

TEST_CASE("frame_state consumes a key press exactly once", "[ui]") {
    frame_state frame;
    frame.keys.push_back({.keycode = 27, .modifiers = 0, .repeat = true});
    frame.keys.push_back({.keycode = 27, .modifiers = 0, .repeat = false});
    REQUIRE(frame.consume_key(27));
    REQUIRE(frame.keys.size() == 1);
    REQUIRE_FALSE(frame.consume_key(27));
}

TEST_CASE("a focused caret breathes and restarts on selection", "[ui]") {
    SECTION("the blink follows the frame time while it stays focused") {
        frame_state frame;
        widget_state state;

        frame.dt = 0.25f;

        const auto opacity = [&](bool selecting, bool restart) {
            return caret_opacity(frame, state, true, selecting, restart);
        };

        REQUIRE(opacity(false, true) == 1.0f);
        REQUIRE(state.caret_phase == 0.0f);
        REQUIRE(state.caret_focused);
        REQUIRE(opacity(true, false) == 1.0f);
        REQUIRE(opacity(false, false) == Catch::Approx(0.5f));
        REQUIRE(state.caret_phase == Catch::Approx(0.25f));
        REQUIRE(opacity(false, false) == Catch::Approx(0.0f).margin(0.001f));
    }

    SECTION("a selection restarts the blink and a fresh key restarts it too") {
        frame_state frame;
        widget_state state;

        frame.dt = 0.25f;
        caret_opacity(frame, state, true, false, false);
        REQUIRE(caret_opacity(frame, state, true, true, false) == 1.0f);
        REQUIRE(state.caret_phase == 0.0f);
        REQUIRE_FALSE(caret_restart(frame));

        frame.keys.push_back({.keycode = SDLK_LSHIFT,
                              .modifiers = SDL_KMOD_LSHIFT,
                              .repeat = false});

        REQUIRE_FALSE(caret_restart(frame));

        frame.keys.push_back(
            {.keycode = SDLK_A, .modifiers = SDL_KMOD_SHIFT, .repeat = true});

        REQUIRE_FALSE(caret_restart(frame));

        frame.keys.push_back(
            {.keycode = SDLK_A, .modifiers = SDL_KMOD_SHIFT, .repeat = false});

        REQUIRE(caret_restart(frame));
    }
}

TEST_CASE("close_layers consumes one navigation action", "[ui]") {
    play_state state;
    REQUIRE_FALSE(close_layers(state));
    state.history_open = true;
    REQUIRE(close_layers(state));
    REQUIRE_FALSE(close_layers(state));
}
