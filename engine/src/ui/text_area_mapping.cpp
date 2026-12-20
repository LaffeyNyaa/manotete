#include "manotete/engine/ui/text_area_mapping.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_unicode.h"

namespace manotete::engine::ui::text_detail {
using core::utf8_codepoint;
using core::utf8_codepoints_before;
using core::utf8_decode;
using core::utf8_next;
using core::utf8_previous;

std::size_t row_at_y(const text_layout &layout, const row_grid &grid, float y) {
    std::size_t row = 0;
    float top = grid.first_top;

    while (row + 1 < layout.lines.size() && y >= top + grid.row_step) {
        top += grid.row_step;
        ++row;
    }

    return row;
}

text_row_position pointer_position(text_engine &engine,
                                   const text_layout &layout,
                                   const text_style &style, const rect &content,
                                   float scroll_shown, float row_step,
                                   const point &at) {
    const std::size_t row = row_at_y(
        layout, {.first_top = content.y - scroll_shown, .row_step = row_step},
        at.y);

    return {
        .row = row,
        .column =
            engine.caret_index(layout.lines.at(row), style, at.x - content.x),
    };
}

std::size_t offset_at_pointer(text_engine &engine, const text_layout &layout,
                              std::string_view run, const text_style &style,
                              const rect &content, float scroll_shown,
                              float row_step, const point &at) {
    const text_row_position position = pointer_position(
        engine, layout, style, content, scroll_shown, row_step, at);

    return text_offset_at(layout, run, position);
}

namespace {
template <class Stop>
std::pair<std::size_t, std::size_t> scan_run(std::string_view line,
                                             std::size_t probe, Stop stop) {
    std::size_t begin = probe;
    std::size_t end = probe;

    while (begin > 0) {
        const std::size_t previous = utf8_previous(line, begin);

        if (stop(utf8_decode(line, previous).code)) {
            break;
        }

        begin = previous;
    }

    while (end < line.size()) {
        const utf8_codepoint decoded = utf8_decode(line, end);

        if (stop(decoded.code)) {
            break;
        }

        end += decoded.length;
    }

    return {begin, end};
}

// A wide glyph is its own word; a space groups the run of spaces; otherwise the
// word extends until a space or wide glyph bounds it.
std::pair<std::size_t, std::size_t> word_bounds(std::string_view line,
                                                std::size_t probe) {
    const utf8_codepoint clicked = utf8_decode(line, probe);

    if (is_wide(clicked.code)) {
        return {probe, probe + clicked.length};
    }

    if (clicked.code == 0x20U) {
        return scan_run(line, probe,
                        [](char32_t code) { return code != 0x20U; });
    }

    return scan_run(line, probe, [](char32_t code) {
        return code == 0x20U || is_wide(static_cast<std::uint32_t>(code));
    });
}
} // namespace

std::pair<std::size_t, std::size_t> word_at(const text_layout &layout,
                                            std::string_view run,
                                            const text_row_position &position) {
    const std::string_view line = layout.lines.at(position.row);

    const std::size_t empty =
        text_offset_at(layout, run, {.row = position.row, .column = 0});

    if (line.empty()) {
        return {empty, empty};
    }

    const std::size_t probe = position.column < line.size()
                                  ? position.column
                                  : utf8_previous(line, line.size());

    const auto [begin, end] = word_bounds(line, probe);

    return {text_offset_at(layout, run, {.row = position.row, .column = begin}),
            text_offset_at(layout, run, {.row = position.row, .column = end})};
}

std::vector<row_byte_span> row_byte_spans(const text_layout &layout,
                                          std::string_view text) {
    const std::size_t rows =
        std::min(layout.lines.size(), layout.line_starts.size());

    std::vector<row_byte_span> spans(layout.lines.size());

    if (rows == 0) {
        return spans;
    }

    std::size_t cursor = 0;
    std::size_t index = 0;

    const auto walk_to = [&text, &cursor, &index](std::size_t target) {
        while (index < target && cursor < text.size()) {
            cursor = utf8_next(text, cursor);
            ++index;
        }

        return cursor;
    };

    for (std::size_t row = 0; row < spans.size(); ++row) {
        const std::size_t source = std::min(row, rows - 1);
        const std::string &line = layout.lines.at(source);
        const std::size_t start = layout.line_starts.at(source);

        spans.at(row).begin = walk_to(start);

        spans.at(row).end =
            walk_to(start + utf8_codepoints_before(line, line.size()));
    }

    return spans;
}

caret_spot caret_spot_of(text_engine &engine, const text_layout &layout,
                         std::string_view run, const text_style &style,
                         const row_grid &grid, std::size_t offset) {
    const text_row_position position = text_row_at(layout, run, offset);

    const float x = engine.caret_offset(layout.lines.at(position.row), style,
                                        position.column);

    const float top =
        grid.first_top + (static_cast<float>(position.row) * grid.row_step);

    return {.row = position.row, .column = position.column, .x = x, .top = top};
}
} // namespace manotete::engine::ui::text_detail
