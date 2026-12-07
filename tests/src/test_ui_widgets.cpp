#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mano/engine/ui/widgets.h"
#include "mano/game/play/rules.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/state.h"

namespace {

using mano::engine::ui::caret_opacity;
using mano::engine::ui::caret_restart;
using mano::engine::ui::frame_state;
using mano::engine::ui::key_event;
using mano::engine::ui::text_charset;
using mano::engine::ui::text_insert;
using mano::engine::ui::widget_state;
using mano::game::play::close_layers;
using mano::game::ui::fade;
using mano::game::ui::message_modal_closed;
using mano::game::ui::play_state;

} // namespace

TEST_CASE("frame key consumption ignores repeats and consumes one press",
          "[ui]") {
    frame_state frame;
    frame.keys.push_back({27, 0, true});
    frame.keys.push_back({27, 0, false});

    REQUIRE(frame.consume_key(27));
    REQUIRE(frame.keys.size() == 1);
    REQUIRE(frame.keys.front().repeat);
    REQUIRE_FALSE(frame.consume_key(27));
}

TEST_CASE("fade approaches its target without overshooting", "[ui]") {
    fade closed;
    closed.target = 1.0f;
    closed.speed = 2.0f;

    closed.advance(0.25f);
    REQUIRE(closed.current == 0.5f);
    REQUIRE_FALSE(closed.settled());

    closed.advance(0.25f);
    REQUIRE(closed.current == 1.0f);
    REQUIRE(closed.settled());

    closed.advance(10.0f);
    REQUIRE(closed.current == 1.0f);

    closed.target = 0.0f;
    closed.advance(1.0f);
    REQUIRE(closed.current == 0.0f);
    REQUIRE(closed.settled());
}

TEST_CASE("message modal text is released only once its fade has closed",
          "[ui]") {
    fade modal;
    REQUIRE(message_modal_closed(modal));

    modal.target = 1.0f;
    REQUIRE_FALSE(message_modal_closed(modal));

    modal.current = 1.0f;
    modal.target = 0.0f;
    REQUIRE_FALSE(message_modal_closed(modal));

    modal.current = 0.5f;
    REQUIRE_FALSE(message_modal_closed(modal));

    modal.current = 0.0f;
    REQUIRE(message_modal_closed(modal));
}

TEST_CASE("text insertion respects the limit after replacing a selection",
          "[ui]") {
    std::string text = "13131";
    std::size_t caret = text.size();
    std::size_t anchor = 0;

    REQUIRE(text_insert(text, caret, anchor, "9", 5, text_charset::Digits));
    REQUIRE(text == "9");
    REQUIRE(caret == 1);
    REQUIRE(anchor == 1);

    text = "123";
    caret = 3;
    anchor = 0;

    REQUIRE_FALSE(
        text_insert(text, caret, anchor, "4567", 3, text_charset::Digits));

    REQUIRE(text == "123");
    REQUIRE(caret == 3);
    REQUIRE(anchor == 0);

    REQUIRE(text_insert(text, caret, anchor, "45", 3, text_charset::Digits));

    REQUIRE(text == "45");
    REQUIRE(caret == 2);
    REQUIRE(anchor == 2);
}

TEST_CASE("text insertion filters only the characters being inserted", "[ui]") {
    std::string text = "a1";
    std::size_t caret = 2;
    std::size_t anchor = 2;

    REQUIRE_FALSE(
        text_insert(text, caret, anchor, "bc", 5, text_charset::Digits));

    REQUIRE(text == "a1");
    REQUIRE(caret == 2);
    REQUIRE(anchor == 2);

    REQUIRE(text_insert(text, caret, anchor, "b2", 5, text_charset::Digits));

    REQUIRE(text == "a12");
    REQUIRE(caret == 3);
    REQUIRE(anchor == 3);

    text = "12";
    caret = 2;
    anchor = 2;

    REQUIRE(
        text_insert(text, caret, anchor, "1:3\n7 ", 0, text_charset::Digits));

    REQUIRE(text == "12137");
    REQUIRE(caret == 5);
    REQUIRE(anchor == 5);
}

TEST_CASE("a limit of zero lets the text grow past any length", "[ui]") {
    std::string text = "12";
    std::size_t caret = 2;
    std::size_t anchor = 2;

    REQUIRE(text_insert(text, caret, anchor, " 3\n", 0, text_charset::Any));
    REQUIRE(text == "12 3\n");
    REQUIRE(caret == text.size());
    REQUIRE(anchor == text.size());
}

TEST_CASE("text insertion puts a newline into the text like any character",
          "[ui]") {
    std::string text = "oneline";
    std::size_t caret = 3;
    std::size_t anchor = 4;

    REQUIRE(text_insert(text, caret, anchor, "\n", 64, text_charset::Any));

    REQUIRE(text == "one\nine");
    REQUIRE(caret == 4);
    REQUIRE(anchor == 4);
}

TEST_CASE("closing a play layer consumes one navigation action", "[ui]") {
    play_state state;

    REQUIRE_FALSE(close_layers(state));

    SECTION("history panel") { state.history_open = true; }

    SECTION("characters panel") { state.characters_open = true; }

    SECTION("server panel") { state.server_open = true; }

    SECTION("admin panel") { state.admin_open = true; }

    SECTION("option menus") {
        state.move_menu_open = true;
        state.stand_menu_open = true;
        state.expression_menu_open = true;
        state.tone_menu_open = true;
    }

    REQUIRE(close_layers(state));
    REQUIRE_FALSE(close_layers(state));
}

TEST_CASE("a blurred caret starts and stays invisible", "[ui]") {
    frame_state frame;
    widget_state state;
    frame.dt = 0.016f;

    REQUIRE(caret_opacity(frame, state, false, false, false) == 0.0f);
    REQUIRE(state.caret_opacity == 0.0f);
    REQUIRE(state.caret_phase == 0.0f);
    REQUIRE_FALSE(state.caret_focused);
}

TEST_CASE("a focused caret breathes and restarts fully visible on input",
          "[ui]") {
    frame_state frame;
    widget_state state;
    frame.dt = 0.25f;

    REQUIRE(caret_opacity(frame, state, true, false, true) == 1.0f);
    REQUIRE(state.caret_phase == 0.0f);
    REQUIRE(state.caret_focused);

    REQUIRE(caret_opacity(frame, state, true, false, false) ==
            Catch::Approx(0.5f));

    REQUIRE(state.caret_phase == Catch::Approx(0.25f));

    REQUIRE(caret_opacity(frame, state, true, false, false) ==
            Catch::Approx(0.0f).margin(0.001f));

    REQUIRE(state.caret_phase == Catch::Approx(0.5f));

    REQUIRE(caret_opacity(frame, state, true, true, false) == 1.0f);
    REQUIRE(state.caret_phase == 0.0f);

    frame.dt = 0.1f;

    const float expected =
        0.5f + 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * 0.1f);

    REQUIRE(caret_opacity(frame, state, true, false, false) ==
            Catch::Approx(expected));

    REQUIRE(caret_opacity(frame, state, true, false, true) == 1.0f);
    REQUIRE(state.caret_phase == 0.0f);
}

TEST_CASE("a blurred caret fades out over several frames", "[ui]") {
    frame_state frame;
    widget_state state;
    frame.dt = 0.016f;

    REQUIRE(caret_opacity(frame, state, true, false, true) == 1.0f);

    REQUIRE(caret_opacity(frame, state, false, false, false) ==
            Catch::Approx(0.92f));

    REQUIRE(caret_opacity(frame, state, false, false, false) ==
            Catch::Approx(0.84f));

    REQUIRE(caret_opacity(frame, state, false, false, false) ==
            Catch::Approx(0.76f));

    frame.dt = 0.1f;

    REQUIRE(caret_opacity(frame, state, false, false, false) ==
            Catch::Approx(0.26f));

    REQUIRE(caret_opacity(frame, state, false, false, false) ==
            Catch::Approx(0.0f).margin(0.001f));

    REQUIRE_FALSE(state.caret_focused);
    REQUIRE(state.caret_phase == 0.0f);
}

TEST_CASE("only a fresh non-modifier key restarts the caret blink", "[ui]") {
    frame_state frame;

    REQUIRE_FALSE(caret_restart(frame));

    frame.keys.push_back({SDLK_LSHIFT, SDL_KMOD_LSHIFT, false});
    REQUIRE_FALSE(caret_restart(frame));

    frame.keys.push_back({SDLK_A, SDL_KMOD_SHIFT, true});
    REQUIRE_FALSE(caret_restart(frame));

    frame.keys.push_back({SDLK_A, SDL_KMOD_SHIFT, false});
    REQUIRE(caret_restart(frame));
}

TEST_CASE("a scroll claim from a text area steers the region's wheel", "[ui]") {
    frame_state frame;

    frame.text_scroll_area = {10.0f, 10.0f, 100.0f, 60.0f};

    frame.mouse = {60.0f, 40.0f};

    REQUIRE(frame.text_scroll_area.contains(frame.mouse));

    frame.mouse = {200.0f, 40.0f};

    REQUIRE_FALSE(frame.text_scroll_area.contains(frame.mouse));

    frame.text_scroll_area = {};

    REQUIRE(frame.text_scroll_area.empty());
}
