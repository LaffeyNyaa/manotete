#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_layout.h"

namespace {
using manotete::engine::ui::text_detail::row_at_y;
using manotete::engine::ui::text_detail::row_grid;
using manotete::engine::ui::text_detail::text_layout;
using manotete::engine::ui::text_detail::text_row_position;
using manotete::engine::ui::text_detail::word_at;

/// A layout whose rows are plain slices of the run, as an unwrapped area
/// produces them.
text_layout make_layout(std::vector<std::string> lines,
                        std::vector<std::size_t> line_starts) {
    text_layout layout;
    layout.lines = std::move(lines);
    layout.line_starts = std::move(line_starts);
    return layout;
}

void check_word(const text_layout &layout, std::string_view run,
                std::size_t row, std::size_t column, std::size_t begin,
                std::size_t end) {
    const auto bounds = word_at(layout, run, {.row = row, .column = column});
    REQUIRE(bounds.first == begin);
    REQUIRE(bounds.second == end);
}
} // namespace

TEST_CASE("text area rows and words come from the painted layout",
          "[ui][text_area]") {
    // pointer_position, offset_at_pointer and caret_spot_of stay uncovered
    // here: each one measures through text_engine, which needs a live renderer.
    const text_layout wrapped =
        make_layout({"hello world", "second line"}, {0, 12});

    const std::string_view run = "hello world\nsecond line";

    SECTION("a click picks the row band its y falls in") {
        const row_grid grid{.first_top = 100.0F, .row_step = 20.0F};

        REQUIRE(row_at_y(wrapped, grid, 100.0F) == 0);
        REQUIRE(row_at_y(wrapped, grid, 119.5F) == 0);
        REQUIRE(row_at_y(wrapped, grid, 120.0F) == 1);
        REQUIRE(row_at_y(wrapped, grid, 0.0F) == 0);
    }

    SECTION("rows past the last band clamp to the last row") {
        const text_layout three = make_layout({"a", "b", "c"}, {0, 2, 4});
        const row_grid grid{.first_top = 0.0F, .row_step = 10.0F};

        REQUIRE(row_at_y(three, grid, 25.0F) == 2);
        REQUIRE(row_at_y(three, grid, 9000.0F) == 2);
        REQUIRE(row_at_y(make_layout({}, {}), grid, 50.0F) == 0);
        REQUIRE(row_at_y(make_layout({"only"}, {0}), grid, 5000.0F) == 0);
    }

    SECTION(
        "the row tops the area scrolled with the eased offset select rows") {
        const text_layout three = make_layout({"a", "b", "c"}, {0, 2, 4});
        const row_grid scrolled{.first_top = -30.0F, .row_step = 20.0F};

        REQUIRE(row_at_y(three, scrolled, 10.0F) == 2);
        REQUIRE(row_at_y(three, scrolled, -10.0F) == 1);
        REQUIRE(row_at_y(three, scrolled, -5.0F) == 1);
        REQUIRE(row_at_y(three, scrolled, -45.0F) == 0);
    }

    SECTION("a double click takes the word under the caret") {
        const text_layout line = make_layout({"slow 快走 now"}, {0});
        const std::string_view mixed = "slow 快走 now";

        check_word(line, mixed, 0, 0, 0, 4);
        check_word(line, mixed, 0, 3, 0, 4);

        // The space run is its own word, so a click between words selects it.
        check_word(line, mixed, 0, 4, 4, 5);
        check_word(line, mixed, 0, 11, 11, 12);
        check_word(line, mixed, 0, 12, 12, 15);
    }

    SECTION("a wide glyph is a word of its own") {
        const text_layout line = make_layout({"slow 快走 now"}, {0});
        const std::string_view mixed = "slow 快走 now";

        check_word(line, mixed, 0, 5, 5, 8);
        // A probe is a byte offset, but the source mapping counts code points,
        // so one landing on a continuation byte is rounded up to the next glyph
        // and answers as an empty range rather than joining the glyph it split.
        check_word(line, mixed, 0, 7, 8, 8);
        check_word(line, mixed, 0, 8, 8, 11);
    }

    SECTION("a probe past the row's end falls back to its last code point") {
        REQUIRE(wrapped.lines.at(0).size() == 11);
        check_word(wrapped, run, 0, 999, 6, 11);
        check_word(wrapped, run, 0, 11, 6, 11);
    }

    SECTION("the word is reported in source offsets across wrapped rows") {
        check_word(wrapped, run, 0, 6, 6, 11);
        check_word(wrapped, run, 1, 0, 12, 18);
        check_word(wrapped, run, 1, 7, 19, 23);
    }

    SECTION("an empty row yields an empty range at its own start") {
        const text_layout blank = make_layout({"", "abc"}, {0, 1});
        const std::string_view gap = "\nabc";

        check_word(blank, gap, 0, 0, 0, 0);
        check_word(blank, gap, 0, 9, 0, 0);
        check_word(blank, gap, 1, 1, 1, 4);
    }
}
