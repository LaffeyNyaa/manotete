#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/ui/text_layout.h"

namespace {

using manotete::engine::ui::text_detail::text_layout;
using manotete::engine::ui::text_detail::text_offset_at;
using manotete::engine::ui::text_detail::text_row_at;
using manotete::engine::ui::text_detail::text_row_position;

text_layout make_layout(std::vector<std::string> lines,
                        std::vector<std::size_t> line_starts) {
    text_layout layout;
    layout.lines = std::move(lines);
    layout.line_starts = std::move(line_starts);
    return layout;
}

void check_row(const text_layout &layout, std::string_view text,
               std::size_t offset, std::size_t row, std::size_t column) {
    const text_row_position position = text_row_at(layout, text, offset);
    REQUIRE(position.row == row);
    REQUIRE(position.column == column);
}

} // namespace

TEST_CASE("a dropped wrap space clamps the caret to the end of its row",
          "[ui]") {
    const text_layout layout = make_layout({"abcde", "fghij"}, {0, 6});
    constexpr std::string_view text = "abcde fghij";

    check_row(layout, text, 0, 0, 0);
    check_row(layout, text, 5, 0, 5);
    check_row(layout, text, 6, 1, 0);
    check_row(layout, text, 9, 1, 3);
    check_row(layout, text, 100, 1, 5);

    REQUIRE(text_offset_at(layout, text, 0, 5) == 5);
    REQUIRE(text_offset_at(layout, text, 1, 0) == 6);
    REQUIRE(text_offset_at(layout, text, 1, 5) == 11);
}

TEST_CASE("a hard newline seals the row it ends", "[ui]") {
    const text_layout layout = make_layout({"first", "second"}, {0, 6});
    constexpr std::string_view text = "first\nsecond";

    check_row(layout, text, 5, 0, 5);
    check_row(layout, text, 6, 1, 0);
    check_row(layout, text, 100, 1, 6);

    REQUIRE(text_offset_at(layout, text, 0, 5) == 5);
    REQUIRE(text_offset_at(layout, text, 1, 0) == 6);
}

TEST_CASE("wrap columns count code points while offsets stay bytes", "[ui]") {
    const text_layout layout = make_layout({"你好", "世界"}, {0, 3});
    constexpr std::string_view text = "你好 世界";

    check_row(layout, text, 6, 0, 6);
    check_row(layout, text, 7, 1, 0);

    REQUIRE(text_offset_at(layout, text, 0, 6) == 6);
    REQUIRE(text_offset_at(layout, text, 1, 0) == 7);
}

TEST_CASE("empty text and positions past the layout clamp without throwing",
          "[ui]") {
    const text_layout empty;

    check_row(empty, "", 0, 0, 0);
    REQUIRE(text_offset_at(empty, "", 0, 0) == 0);

    const text_layout blank = make_layout({""}, {0});

    check_row(blank, "", 3, 0, 0);
    REQUIRE(text_offset_at(blank, "", 0, 5) == 0);

    const text_layout wrapped = make_layout({"abcde", "fghij"}, {0, 6});
    constexpr std::string_view text = "abcde fghij";

    REQUIRE(text_offset_at(wrapped, text, 9, 9) == 11);
}
