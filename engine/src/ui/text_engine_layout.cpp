#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_unicode.h"

namespace manotete::engine::ui::text_detail {
namespace {
using core::utf8_byte_at;
using core::utf8_codepoint;
using core::utf8_codepoints_before;
using core::utf8_decode;

struct layout_helpers {
    static std::uint64_t layout_key(std::string_view text,
                                    std::span<const std::int32_t> fields) {
        const std::uint64_t hash = core::fnv1a(text);

        return core::fnv1a_bytes(fields.data(),
                                 fields.size() * sizeof(std::int32_t), {hash});
    }

    /// How many entries an overflowing cache samples before it drops the oldest
    /// of them: the cache keeps no insertion order, and an exact oldest-first
    /// choice would have to scan every entry on every miss.
    static constexpr std::size_t eviction_probe_entries = 32;

    /// Drops one layout so the cache can take a new one. Any victim serves: one
    /// key names one set of row fields, so an early eviction costs a rebuild
    /// and never a different frame, and only the hit rate reads how old the
    /// victim was.
    static void evict_layout(text_engine_state &state) {
        auto &layouts = state.layouts;
        auto victim = layouts.begin();
        auto probe = victim;

        for (std::size_t steps = 0;
             steps < eviction_probe_entries && probe != layouts.end();
             ++steps, ++probe) {
            if (probe->second.used < victim->second.used) {
                victim = probe;
            }
        }

        layouts.erase(victim);
    }

    /// What the placer may do to one scanned unit: a space offers a break after
    /// itself, a wide glyph offers a break before itself, and a break unit owes
    /// a row of its own regardless of width.
    enum class unit_kind : std::uint8_t { Narrow, Space, Wide, LineBreak };

    /// One indivisible piece of the run: a byte range the placer only ever
    /// consumes whole, so a soft break can never land inside a multi-byte
    /// glyph.
    struct line_unit {
        std::size_t offset = 0;
        std::size_t length = 0;
        float advance = 0.0F;
        unit_kind kind = unit_kind::Narrow;
    };

    /// Classifies a code point for the placer. A space wins over its wide flag
    /// so an ideographic space still offers a break after itself rather than
    /// before, which is where a reader expects a row to end.
    static unit_kind unit_kind_of(std::uint32_t codepoint) {
        if (codepoint == 0x20U) {
            return unit_kind::Space;
        }

        if (is_wide(codepoint)) {
            return unit_kind::Wide;
        }

        return unit_kind::Narrow;
    }

    /// Everything the three layout stages share. The scanner only reads `text`,
    /// `cursor`, `face`, `size` and `state`; the placer owns the row in
    /// progress
    /// (`line_begin`, `line_width`, `break_width`, `last_break`) and the
    /// running code point count (`consumed`, `line_start`) that keeps the caret
    /// in step with the source; the finisher needs the style, the width limit
    /// and the flags again because the ellipsis rule only applies to the last
    /// row and only outside wrapping. Splitting those lifetimes into separate
    /// locals would mean re-deriving them at every row boundary, and any
    /// re-derivation that rounds or recounts differently moves a break.
    struct line_builder {
        text_engine_state *state;
        const text_style *style;
        std::string_view text;
        text_layout *out;
        font_face face;
        float size = 0.0F;
        float limit = 0.0F;
        bool wrap = false;
        bool ellipsis = false;
        std::size_t cursor = 0;
        std::size_t consumed = 0;
        std::size_t line_begin = 0;
        std::size_t line_start = 0;
        float line_width = 0.0F;
        float break_width = 0.0F;
        std::size_t last_break = std::string_view::npos;
    };

    static line_builder make_line_builder(text_engine_state &state,
                                          std::string_view text,
                                          const text_style &style, float width,
                                          bool wrap, bool ellipsis,
                                          text_layout &out) {
        out.lines.clear();
        out.line_widths.clear();
        out.line_starts.clear();
        out.width = 0.0F;
        out.height = 0.0F;

        line_builder builder{
            .state = &state,
            .style = &style,
            .text = text,
            .out = &out,
            .face = state.rasterizer.canonical_face(style.face),
            .size = static_cast<float>(style.size),
            .limit = width > 0.0F ? width : 0.0F,
            .wrap = wrap,
            .ellipsis = ellipsis,
        };

        return builder;
    }

    /// Appends one row ending at `end` and folds its measured width into the
    /// run width, which is what every caller of the layout reads as the widest
    /// row.
    /// @throws std::bad_alloc when a container or string grows.
    static void builder_emit_line(line_builder &builder, std::size_t end,
                                  float emitted) {
        builder.out->lines.emplace_back(
            builder.text.substr(builder.line_begin, end - builder.line_begin));

        builder.out->line_widths.push_back(emitted);
        builder.out->line_starts.push_back(builder.line_start);
        builder.out->width = std::max(builder.out->width, emitted);
    }

    /// Ends the row at a hard line break: the break byte itself is consumed but
    /// never measured, so the next row starts on the following byte.
    static void builder_break_line(line_builder &builder) {
        builder_emit_line(builder, builder.cursor, builder.line_width);

        builder.cursor += 1;
        builder.line_begin = builder.cursor;
        builder.consumed += 1;
        builder.line_start = builder.consumed;
        builder.line_width = 0.0F;
        builder.last_break = std::string_view::npos;
    }

    /// Ends the row at the last offered break and rewinds to it. Rows are cut
    /// at the last break so the earlier row keeps the width it had when the
    /// break was offered; wrapping at the overflow point itself would split a
    /// word wherever it happened to cross the limit.
    static void builder_soft_break(line_builder &builder) {
        const std::size_t split =
            builder.last_break != std::string_view::npos &&
                    builder.last_break > builder.line_begin
                ? builder.last_break
                : builder.cursor;

        const float emitted =
            split == builder.cursor ? builder.line_width : builder.break_width;

        builder_emit_line(builder, split, emitted);

        const std::size_t overflow = builder.cursor;

        builder.line_begin = split;

        while (builder.line_begin < builder.text.size() &&
               builder.text.at(builder.line_begin) == ' ') {
            ++builder.line_begin;
        }

        if (builder.line_begin < overflow) {
            std::size_t tail = 0;

            for (std::size_t probe = builder.line_begin; probe < overflow;) {
                probe += utf8_decode(builder.text, probe).length;
                ++tail;
            }

            builder.consumed -= tail;
        } else {
            builder.consumed += builder.line_begin - overflow;
        }

        builder.cursor = builder.line_begin;
        builder.line_start = builder.consumed;
        builder.line_width = 0.0F;
        builder.last_break = std::string_view::npos;
    }

    /// Places one unit: a break unit ends the row, an overflowing unit first
    /// cuts the row at the offered break, and anything else joins the row in
    /// progress. Testing the overflow before adding the advance is what keeps a
    /// unit that exactly fills the limit on the current row.
    static void builder_push_unit(line_builder &builder,
                                  const line_unit &unit) {
        if (unit.kind == unit_kind::LineBreak) {
            builder_break_line(builder);
            return;
        }

        if (builder.wrap && builder.limit > 0.0F &&
            builder.line_width + unit.advance > builder.limit &&
            builder.cursor > builder.line_begin) {
            builder_soft_break(builder);
            return;
        }

        builder.line_width += unit.advance;
        builder.consumed += 1;

        if (unit.kind == unit_kind::Space) {
            builder.last_break = unit.offset + unit.length;
            builder.break_width = builder.line_width;
        } else if (unit.kind == unit_kind::Wide) {
            builder.last_break = unit.offset;
            builder.break_width = builder.line_width - unit.advance;
        }

        builder.cursor = unit.offset + unit.length;
    }

    /// Scans the next unit at the cursor. A run with no wrap or no width still
    /// walks the whole text, because the rows the placer records are the same
    /// rows the caret maps back through.
    static bool builder_next_unit(line_builder &builder, line_unit &unit) {
        if (builder.cursor >= builder.text.size()) {
            return false;
        }

        if (builder.text.at(builder.cursor) == '\n') {
            unit = line_unit{
                .offset = builder.cursor,
                .length = 1,
                .advance = 0.0F,
                .kind = unit_kind::LineBreak,
            };

            return true;
        }

        const utf8_codepoint decoded =
            utf8_decode(builder.text, builder.cursor);

        const float advance =
            builder.state->advance_of(builder.face, decoded.code, builder.size);

        unit = line_unit{
            .offset = builder.cursor,
            .length = decoded.length,
            .advance = advance,
            .kind = unit_kind_of(decoded.code),
        };

        return true;
    }

    /// Resolves the row pitch once per run: an explicit style height wins, and
    /// a zero falls back to the face's natural height, which is the value the
    /// caller's stack of rows must use to match the glyphs it paints.
    static float builder_line_height(const line_builder &builder) {
        return builder.style->line_height > 0.0F
                   ? builder.style->line_height
                   : builder.state->natural_line_height(builder.face,
                                                        builder.size);
    }

    /// Closes the run: the trailing row has no terminator, so it is emitted
    /// here, and the omitted-row-indicator rule and the stacked row heights
    /// follow only once the row count is final.
    static void builder_finish(line_builder &builder) {
        builder_emit_line(builder, builder.text.size(), builder.line_width);

        if (builder.ellipsis && !builder.wrap && builder.limit > 0.0F) {
            std::string &line = builder.out->lines.back();

            if (builder.out->line_widths.back() > builder.limit &&
                !line.empty()) {
                float visible = 0.0F;
                std::size_t end = 0;

                const float ellipsis_width = builder.state->advance_of(
                    builder.face, ellipsis_codepoint, builder.size);

                while (end < line.size()) {
                    const utf8_codepoint decoded = utf8_decode(line, end);

                    const float advance = builder.state->advance_of(
                        builder.face, decoded.code, builder.size);

                    if (visible + advance + ellipsis_width > builder.limit) {
                        break;
                    }

                    visible += advance;
                    end += decoded.length;
                }

                const float shown = visible + ellipsis_width;

                std::string shortened = line.substr(0, end);

                shortened.append(ellipsis_text);
                builder.out->lines.back() = std::move(shortened);
                builder.out->line_widths.back() = shown;
                builder.out->width = std::min(builder.limit, shown);
            }
        }

        const float line_height = builder_line_height(builder);
        const float gap = builder.style->line_gap;
        const auto line_count = static_cast<float>(builder.out->lines.size());

        builder.out->height = (line_count * line_height) +
                              (gap * std::max(0.0F, line_count - 1.0F));
    }

    static void build_lines(text_engine_state &state, std::string_view text,
                            const text_style &style, float width, bool wrap,
                            bool ellipsis, text_layout &out) {
        line_builder builder =
            make_line_builder(state, text, style, width, wrap, ellipsis, out);

        line_unit unit;

        while (builder_next_unit(builder, unit)) {
            builder_push_unit(builder, unit);
        }

        builder_finish(builder);
    }
};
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

    const std::uint64_t key = layout_helpers::layout_key(text, fields);
    auto &cache = state.layouts;
    const auto cached = cache.find(key);

    if (cached != layouts.end()) {
        cached->second.used = ++state.layout_clock;
        return cached->second.layout;
    }

    if (static_cast<int>(cache.size()) >= maximum_cache_entries) {
        layout_helpers::evict_layout(state);
    }

    auto built = std::make_shared<text_layout>();

    layout_helpers::build_lines(state, text, style, width, wrap, ellipsis,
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
