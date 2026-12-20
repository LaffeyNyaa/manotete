#include <cstddef>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_layout.h"
#include "manotete/tests/test_text_layout.h"

namespace {
using manotete::engine::ui::text_detail::text_layout;
using manotete::engine::ui::text_detail::text_offset_at;
using manotete::engine::ui::text_detail::text_row_at;
using manotete::engine::ui::text_detail::text_row_position;
using manotete::tests::make_layout;

void check_row(const text_layout &layout, std::string_view text,
               std::size_t offset, text_row_position expected) {
    const auto position = text_row_at(layout, text, offset);
    REQUIRE(position.row == expected.row);
    REQUIRE(position.column == expected.column);
}
} // namespace

TEST_CASE("the layout maps offsets to rows and back", "[ui]") {
    SECTION("a dropped wrap space clamps the caret to the end of its row") {
        const auto layout = make_layout({"abcde", "fghij"}, {0, 6});
        const std::string_view text = "abcde fghij";

        check_row(layout, text, 0, {.row = 0, .column = 0});
        check_row(layout, text, 5, {.row = 0, .column = 5});
        check_row(layout, text, 6, {.row = 1, .column = 0});
        check_row(layout, text, 9, {.row = 1, .column = 3});
        check_row(layout, text, 100, {.row = 1, .column = 5});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 5}) == 5);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 6);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 5}) == 11);
    }

    SECTION("a hard newline seals the row it ends") {
        const auto layout = make_layout({"first", "second"}, {0, 6});
        const std::string_view text = "first\nsecond";

        check_row(layout, text, 5, {.row = 0, .column = 5});
        check_row(layout, text, 6, {.row = 1, .column = 0});
        check_row(layout, text, 100, {.row = 1, .column = 6});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 5}) == 5);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 6);
    }

    SECTION("wrap columns count code points while offsets stay bytes") {
        const auto layout = make_layout({"你好", "世界"}, {0, 3});
        const std::string_view text = "你好 世界";

        check_row(layout, text, 6, {.row = 0, .column = 6});
        check_row(layout, text, 7, {.row = 1, .column = 0});
        REQUIRE(text_offset_at(layout, text, {.row = 0, .column = 6}) == 6);
        REQUIRE(text_offset_at(layout, text, {.row = 1, .column = 0}) == 7);
    }

    SECTION("empty text and positions past the layout clamp without throwing") {
        const text_layout empty;

        check_row(empty, "", 0, {.row = 0, .column = 0});
        REQUIRE(text_offset_at(empty, "", {.row = 0, .column = 0}) == 0);
        const auto blank = make_layout({""}, {0});
        check_row(blank, "", 3, {.row = 0, .column = 0});
        REQUIRE(text_offset_at(blank, "", {.row = 0, .column = 5}) == 0);
        const auto wrapped = make_layout({"abcde", "fghij"}, {0, 6});

        REQUIRE(text_offset_at(wrapped, "abcde fghij",
                               {.row = 9, .column = 9}) == 11);
    }
}
