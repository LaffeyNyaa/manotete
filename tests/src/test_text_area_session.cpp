#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include <SDL3/SDL.h>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_area_session.h"

namespace {
namespace ui = manotete::engine::ui;

/// Owns what the session only points at, so no case can dangle.
struct area_fixture {
    ui::frame_state frame;
    ui::widget_state state;
    std::string text;
    ui::text_area_session session;

    explicit area_fixture(std::string initial = "start")
        : text(std::move(initial)) {
        session.frame = &frame;
        session.state = &state;
        session.text = &text;
        session.max_length = 64;
        session.focused = true;
        state.caret = text.size();
        state.anchor = text.size();
    }

    /// One frame with the area holding the keyboard. The widget re-tracks the
    /// buffer after an edit, which is what its draw pass does on a change.
    void press(std::uint32_t keycode, std::uint16_t modifiers = 0) {
        frame.keys = {
            ui::key_event{.keycode = keycode, .modifiers = modifiers},
        };

        session.recorded = false;
        session.result = {};
        ui::handle_text_area_keys(session);
        frame.keys.clear();

        if (session.result.changed) {
            state.history_text = text;
            state.history_text_valid = true;
        }
    }

    /// The start of a frame in which the screen rather than the area edited.
    void fresh_frame() {
        session.recorded = false;
        session.result = {};
    }
};
} // namespace

TEST_CASE("text area session records, edits and replays undo",
          "[ui][text_area]") {
    // The arrow rows, the click mapping and the caret's spot stay out: they
    // measure glyphs through text_engine, which needs a renderer.
    SECTION("one frame records one snapshot however often it is asked") {
        area_fixture area;

        ui::text_area_record(area.session);
        ui::text_area_record(area.session);

        REQUIRE(area.session.recorded);
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.undo.front().text == "start");
        REQUIRE(area.state.undo.front().caret == 5);
    }

    SECTION("the history bounds itself to fifty snapshots") {
        area_fixture area("");
        std::string &text = area.text;

        for (int round = 0; round < 55; ++round) {
            ui::text_area_record(area.session);
            area.session.recorded = false;
            text.push_back('x');
        }

        REQUIRE(area.state.undo.size() == 50);
        REQUIRE(area.state.undo.front().text.size() == 5);
        REQUIRE(area.state.undo.back().text.size() == 54);
    }

    SECTION("a buffer the screen swapped drops the stale history") {
        area_fixture area;

        REQUIRE_FALSE(ui::text_area_history_synced(area.session));
        REQUIRE(area.state.history_text_valid);
        REQUIRE(area.state.history_text == "start");

        ui::text_area_record(area.session);
        REQUIRE(ui::text_area_history_synced(area.session));
        REQUIRE(area.state.undo.size() == 1);

        area.text = "replaced by the screen";
        area.fresh_frame();

        REQUIRE_FALSE(ui::text_area_history_synced(area.session));
        REQUIRE(area.state.undo.empty());

        ui::text_area_record(area.session);
        area.text.push_back('!');
        area.fresh_frame();
        ui::text_area_record(area.session);

        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.undo.back().text == "replaced by the screen!");
    }

    SECTION("a refused insert records nothing and leaves the buffer alone") {
        area_fixture area("hello");
        area.session.max_length = 5;

        REQUIRE_FALSE(ui::text_area_insert(area.session, "x"));
        REQUIRE(area.text == "hello");
        REQUIRE(area.state.undo.empty());
        REQUIRE_FALSE(area.session.recorded);
    }

    SECTION("an insert replaces the selection before the limit is checked") {
        area_fixture area("hello world");
        area.state.caret = area.text.size();
        area.state.anchor = 0;

        REQUIRE(ui::text_area_insert(area.session, "ab"));
        REQUIRE(area.text == "ab");
        REQUIRE(area.state.caret == 2);
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.undo.front().caret == 11);
        REQUIRE(area.state.undo.front().anchor == 0);
    }

    SECTION("erasing a selection folds the caret onto the anchor") {
        area_fixture area("abcdef");
        area.state.caret = area.state.anchor = 2;

        REQUIRE_FALSE(ui::text_area_erase_selection(area.session));
        REQUIRE(area.state.undo.empty());
        area.state.anchor = 4;

        REQUIRE(ui::text_area_erase_selection(area.session));
        REQUIRE(area.text == "abef");
        REQUIRE(area.state.caret == 2);
        REQUIRE(area.state.anchor == 2);
        REQUIRE(area.session.result.changed);
        REQUIRE(area.session.moved);
        REQUIRE(area.state.undo.front().text == "abcdef");
    }

    SECTION("undo and redo are mirrors that carry the selection") {
        area_fixture area;
        ui::text_area_record(area.session);
        area.text = "edited";
        area.state.caret = 3;

        ui::text_area_replay(area.session, true);

        REQUIRE(area.text == "start");
        REQUIRE(area.state.caret == 5);
        REQUIRE(area.state.undo.empty());
        REQUIRE(area.state.redo.front().text == "edited");
        REQUIRE(area.state.redo.front().caret == 3);
        REQUIRE(area.session.result.changed);

        ui::text_area_replay(area.session, false);

        REQUIRE(area.text == "edited");
        REQUIRE(area.state.caret == 3);
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.redo.empty());
    }

    SECTION("keys reach the buffer only while the area holds focus") {
        area_fixture area;
        area.session.focused = false;
        area.frame.text_input = "typed";
        ui::handle_text_area_keys(area.session);

        REQUIRE(area.text == "start");
        REQUIRE_FALSE(area.session.result.focused);

        area.session.focused = true;
        area.frame.composition = "candidate";
        area.frame.text_input.clear();
        area.frame.keys = {ui::key_event{.keycode = SDLK_BACKSPACE}};
        ui::handle_text_area_keys(area.session);

        REQUIRE(area.text == "start");
        REQUIRE(area.session.result.focused);

        area.frame.composition.clear();
        area.frame.keys.clear();
        area.frame.text_input = "typed";
        ui::handle_text_area_keys(area.session);

        REQUIRE(area.text == "starttyped");
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.caret == 10);
    }

    SECTION("a commit lands even while the composition is still open") {
        // Only finished text reaches `text_input`, so a candidate confirmed in
        // the same frame the next composition starts must not be dropped
        // together with the keys the input method owns.
        area_fixture area;
        area.frame.composition = "ni";
        area.frame.text_input = "你";
        area.frame.keys = {ui::key_event{.keycode = SDLK_BACKSPACE}};
        ui::handle_text_area_keys(area.session);

        REQUIRE(area.text == "start你");
        REQUIRE(area.frame.text_input.empty());
        REQUIRE(area.state.caret == 8);
        REQUIRE(area.state.undo.size() == 1);
    }

    SECTION("typed text loses its carriage returns before the edit") {
        area_fixture area;
        area.frame.text_input = "hi\r\n";
        ui::handle_text_area_keys(area.session);

        REQUIRE(area.text == "starthi\n");
        REQUIRE(area.frame.text_input.empty());
        REQUIRE(area.state.caret == 8);
    }

    SECTION("backspace and delete erase one code point each side") {
        area_fixture area("a你b");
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
        area_fixture area("first\nsecond\nthird");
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
        area_fixture area;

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
