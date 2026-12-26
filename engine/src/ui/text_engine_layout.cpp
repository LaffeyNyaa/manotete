#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string_view>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_layout_builder.h"

namespace manotete::engine::ui::text_detail {
namespace {
using core::utf8_byte_at;
using core::utf8_codepoints_before;
} // namespace

std::shared_ptr<const text_layout>
text_engine_state::get_layout(std::string_view text, const text_style &style,
                              float width, bool wrap, bool ellipsis) {
    auto &state = *this;

    const std::array<std::int32_t, 8> fields = {
        static_cast<std::int32_t>(style.size),
        static_cast<std::int32_t>(style.face),
        static_cast<std::int32_t>(style.align),
        wrap ? 1 : 0,
        ellipsis ? 1 : 0,
        static_cast<std::int32_t>(std::lround(style.line_height * 4.0F)),
        static_cast<std::int32_t>(std::lround(style.line_gap * 4.0F)),
        static_cast<std::int32_t>(std::lround(width * 4.0F)),
    };

    const std::uint64_t key = text_layout_builder::layout_key(text, fields);
    auto &cache = state.layouts;
    const auto cached = cache.find(key);

    if (cached != layouts.end()) {
        cached->second.used = ++state.layout_clock;
        return cached->second.layout;
    }

    if (static_cast<int>(cache.size()) >= maximum_cache_entries) {
        text_layout_builder::evict_layout(state);
    }

    auto built = std::make_shared<text_layout>();

    text_layout_builder::build_lines(state, text, style, width, wrap, ellipsis,
                                     *built);

    const std::uint64_t used = ++state.layout_clock;

    cache.emplace(key, layout_cache_entry{.layout = built, .used = used});

    return built;
}

text_row_position text_row_at(const text_layout &layout, std::string_view text,
                              std::size_t offset) {
    const std::size_t rows =
        std::min(layout.lines.size(), layout.line_starts.size());

    if (rows == 0) {
        return {};
    }

    const std::size_t index =
        utf8_codepoints_before(text, std::min(offset, text.size()));

    const auto found = std::upper_bound(
        layout.line_starts.begin(),
        layout.line_starts.begin() + static_cast<std::ptrdiff_t>(rows), index);

    const auto found_row = static_cast<std::size_t>(
        std::distance(layout.line_starts.begin(), found));

    const std::size_t row = found_row - 1U;

    const std::string_view line = layout.lines.at(row);
    const std::size_t start = layout.line_starts.at(row);
    const std::size_t column_codepoints = index > start ? index - start : 0;

    const std::size_t column =
        std::min(utf8_byte_at(line, column_codepoints), line.size());

    return {.row = row, .column = column};
}

std::size_t text_offset_at(const text_layout &layout, std::string_view text,
                           const text_row_position &position) {
    const std::size_t rows =
        std::min(layout.lines.size(), layout.line_starts.size());

    if (rows == 0) {
        return 0;
    }

    const std::size_t clamped_row = std::min(position.row, rows - 1);
    const std::string_view line = layout.lines.at(clamped_row);
    const std::size_t clamped_column = std::min(position.column, line.size());

    const std::size_t index = layout.line_starts.at(clamped_row) +
                              utf8_codepoints_before(line, clamped_column);

    return std::min(utf8_byte_at(text, index), text.size());
}
} // namespace manotete::engine::ui::text_detail
