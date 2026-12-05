#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "mano/engine/ui/widgets.h"

#include "mano/game/play/rules.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/state.h"

namespace {

using mano::engine::ui::caret_opacity;
using mano::engine::ui::frame_state;
using mano::engine::ui::key_event;
using mano::engine::ui::text_charset;
using mano::engine::ui::text_insert;
using mano::engine::ui::text_line_index;
using mano::engine::ui::text_line_starts;
using mano::engine::ui::text_line_text;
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

TEST_CASE("caret fades in and out without opening text input", "[ui]") {
    frame_state frame;
    widget_state state;
    frame.dt = 0.05f;

    const float expected =
        0.5f + 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * 0.05f);

    REQUIRE(caret_opacity(frame, state, true, false, false) ==
            Catch::Approx(expected));

    frame.dt = 1.0f;

    REQUIRE(caret_opacity(frame, state, false, false, false) == 0.0f);
    REQUIRE_FALSE(state.caret_focused);
    REQUIRE(frame.text_focus_id == 0);
}

TEST_CASE("caret input restart and selection stay fully visible", "[ui]") {
    frame_state frame;
    widget_state state;
    frame.dt = 0.25f;

    const float quarter =
        0.5f + 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * 0.25f);

    REQUIRE(caret_opacity(frame, state, true, false, false) ==
            Catch::Approx(quarter));

    REQUIRE(caret_opacity(frame, state, true, false, true) == 1.0f);
    REQUIRE(state.caret_phase == 0.0f);

    frame.dt = 0.5f;

    REQUIRE(caret_opacity(frame, state, true, true, false) == 1.0f);
    REQUIRE(state.caret_phase == 0.0f);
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

TEST_CASE("line helpers split text into newline-terminated rows", "[ui]") {
    const std::string text = "first\nsecond\n\nlast";

    const std::vector<std::size_t> starts = text_line_starts(text);

    REQUIRE(starts == std::vector<std::size_t>{0, 6, 13, 14});
    REQUIRE(text_line_index(starts, 0) == 0);
    REQUIRE(text_line_index(starts, 5) == 0);
    REQUIRE(text_line_index(starts, 6) == 1);
    REQUIRE(text_line_index(starts, 13) == 2);
    REQUIRE(text_line_index(starts, 14) == 3);
    REQUIRE(text_line_index(starts, 100) == 3);

    REQUIRE(text_line_text(text, starts, 0) == "first");
    REQUIRE(text_line_text(text, starts, 1) == "second");
    REQUIRE(text_line_text(text, starts, 2).empty());
    REQUIRE(text_line_text(text, starts, 3) == "last");
    REQUIRE(text_line_text(text, starts, 4).empty());

    const std::vector<std::size_t> single = text_line_starts("no newline");

    REQUIRE(single == std::vector<std::size_t>{0});
    REQUIRE(text_line_text("no newline", single, 0) == "no newline");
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

    const std::vector<std::size_t> starts = text_line_starts(text);

    REQUIRE(starts == std::vector<std::size_t>{0, 4});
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
    }

    REQUIRE(close_layers(state));
    REQUIRE_FALSE(close_layers(state));
}
