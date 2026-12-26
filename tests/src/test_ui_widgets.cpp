#include <cstddef>
#include <string>

#include <SDL3/SDL.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/widgets.h"

namespace {
using manotete::engine::ui::frame;
namespace ui = manotete::engine::ui;
using manotete::engine::ui::text_charset;
using manotete::engine::ui::widget_state;

constexpr text_charset digits = text_charset::Digits;
constexpr text_charset any = text_charset::Any;
} // namespace

TEST_CASE(
    "text_edit_buffer inserts the selection and filters the incoming text",
    "[ui]") {
    frame buffer_frame;

    SECTION("a replace and a filtered paste") {
        std::string text = "13131";
        std::size_t caret = text.size();
        std::size_t anchor = 0;

        REQUIRE(ui::text_edit_buffer::text_insert(text, caret, anchor, "9", 5,
                                                  digits));

        REQUIRE(text == "9");
        REQUIRE(caret == 1);
        REQUIRE(anchor == 1);

        text = "12";
        caret = 2;
        anchor = 2;

        REQUIRE(ui::text_edit_buffer::text_insert(text, caret, anchor,
                                                  "1:3\n7 ", 0, digits));

        REQUIRE(text == "12137");
    }

    SECTION("free text keeps a newline and an over-limit insert is refused") {
        std::string text = "oneline";
        std::size_t caret = 3;
        std::size_t anchor = 4;

        REQUIRE(ui::text_edit_buffer::text_insert(text, caret, anchor, "\n", 64,
                                                  any));

        REQUIRE(text == "one\nine");

        text = "123";
        caret = 3;
        anchor = 0;

        REQUIRE_FALSE(ui::text_edit_buffer::text_insert(text, caret, anchor,
                                                        "4567", 3, digits));

        REQUIRE(text == "123");

        REQUIRE(ui::text_edit_buffer::text_insert(text, caret, anchor, "45", 3,
                                                  digits));

        REQUIRE(text == "45");
        REQUIRE(caret == 2);
    }
}

TEST_CASE("frame consumes a key press exactly once", "[ui]") {
    class frame frame;

    frame.keys().set_keys({
        ui::key_event{.keycode = 27, .modifiers = 0, .repeat = true},
        ui::key_event{.keycode = 27, .modifiers = 0, .repeat = false},
    });

    REQUIRE(frame.consume_key(27));
    REQUIRE(frame.keys().keys().size() == 1);
    REQUIRE_FALSE(frame.consume_key(27));
}

TEST_CASE("a focused caret breathes and restarts on selection", "[ui]") {
    SECTION("the blink follows the frame time while it stays focused") {
        class frame frame;
        widget_state state;

        frame.metrics().reset({.dt = 0.25F});

        const auto opacity = [&](bool selecting, bool restart) {
            return frame.buffer().caret_opacity(state, true, selecting,
                                                restart);
        };

        REQUIRE(opacity(false, true) == 1.0F);
        REQUIRE(state.caret_phase == 0.0F);
        REQUIRE(state.caret_focused);
        REQUIRE(opacity(true, false) == 1.0F);
        REQUIRE(opacity(false, false) == Catch::Approx(0.5F));
        REQUIRE(state.caret_phase == Catch::Approx(0.25F));
        REQUIRE(opacity(false, false) == Catch::Approx(0.0F).margin(0.001F));
    }

    SECTION("a selection restarts the blink and a fresh key restarts it too") {
        class frame frame;
        widget_state state;

        frame.metrics().reset({.dt = 0.25F});
        frame.buffer().caret_opacity(state, true, false, false);
        REQUIRE(frame.buffer().caret_opacity(state, true, true, false) == 1.0F);
        REQUIRE(state.caret_phase == 0.0F);
        REQUIRE_FALSE(frame.buffer().caret_restart());

        frame.keys().set_keys({
            ui::key_event{
                .keycode = SDLK_LSHIFT,
                .modifiers = SDL_KMOD_LSHIFT,
                .repeat = false,
            },
        });

        REQUIRE_FALSE(frame.buffer().caret_restart());

        frame.keys().set_keys({
            ui::key_event{
                .keycode = SDLK_A,
                .modifiers = SDL_KMOD_SHIFT,
                .repeat = true,
            },
        });

        REQUIRE_FALSE(frame.buffer().caret_restart());

        frame.keys().set_keys({
            ui::key_event{
                .keycode = SDLK_A,
                .modifiers = SDL_KMOD_SHIFT,
                .repeat = false,
            },
        });

        REQUIRE(frame.buffer().caret_restart());
    }
}
