#include <cstddef>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_area_session.h"
#include "manotete/tests/test_text_area_fixture.h"

namespace {
namespace ui = manotete::engine::ui;
using manotete::tests::text_area_fixture;
} // namespace

TEST_CASE("text area session records, edits and replays undo",
          "[ui][text_area]") {
    // The arrow rows, the click mapping and the caret's spot stay out: they
    // measure glyphs through text_engine, which needs a renderer.
    SECTION("one frame records one snapshot however often it is asked") {
        text_area_fixture area;

        ui::text_area_record(area.session);
        ui::text_area_record(area.session);

        REQUIRE(area.session.recorded);
        REQUIRE(area.state.undo.size() == 1);
        REQUIRE(area.state.undo.front().text == "start");
        REQUIRE(area.state.undo.front().caret == 5);
    }

    SECTION("the history bounds itself to fifty snapshots") {
        text_area_fixture area("");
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
        text_area_fixture area;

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
        text_area_fixture area("hello");
        area.session.max_length = 5;

        REQUIRE_FALSE(ui::text_area_insert(area.session, "x"));
        REQUIRE(area.text == "hello");
        REQUIRE(area.state.undo.empty());
        REQUIRE_FALSE(area.session.recorded);
    }

    SECTION("an insert replaces the selection before the limit is checked") {
        text_area_fixture area("hello world");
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
        text_area_fixture area("abcdef");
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
        text_area_fixture area;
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
}
