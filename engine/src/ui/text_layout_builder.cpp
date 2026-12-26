#include "manotete/engine/ui/text_layout_builder.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_layout_builder_internal_types.h"
#include "manotete/engine/ui/text_unicode.h"

namespace manotete::engine::ui::text_detail {
namespace {
using core::utf8_codepoint;
using core::utf8_decode;

/// How many entries an overflowing cache samples before it drops the oldest
/// of them: the cache keeps no insertion order, and an exact oldest-first
/// choice would have to scan every entry on every miss.
constexpr std::size_t eviction_probe_entries = 32;
} // namespace

std::uint64_t
text_layout_builder::layout_key(std::string_view text,
                                std::span<const std::int32_t> fields) {
    const std::uint64_t hash = core::fnv1a(text);

    return core::fnv1a_bytes(fields.data(),
                             fields.size() * sizeof(std::int32_t), {hash});
}

void text_layout_builder::evict_layout(text_engine_state &state) {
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

text_layout_builder::unit_kind
text_layout_builder::unit_kind_of(std::uint32_t codepoint) {
    if (codepoint == 0x20U) {
        return unit_kind::Space;
    }

    if (is_wide(codepoint)) {
        return unit_kind::Wide;
    }

    return unit_kind::Narrow;
}

text_layout_builder::line_builder text_layout_builder::make_line_builder(
    text_engine_state &state, std::string_view text, const text_style &style,
    float width, bool wrap, bool ellipsis, text_layout &out) {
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

void text_layout_builder::builder_emit_line(line_builder &builder,
                                            std::size_t end, float emitted) {
    builder.out->lines.emplace_back(
        builder.text.substr(builder.line_begin, end - builder.line_begin));

    builder.out->line_widths.push_back(emitted);
    builder.out->line_starts.push_back(builder.line_start);
    builder.out->width = std::max(builder.out->width, emitted);
}

void text_layout_builder::builder_break_line(line_builder &builder) {
    builder_emit_line(builder, builder.cursor, builder.line_width);

    builder.cursor += 1;
    builder.line_begin = builder.cursor;
    builder.consumed += 1;
    builder.line_start = builder.consumed;
    builder.line_width = 0.0F;
    builder.last_break = std::string_view::npos;
}

void text_layout_builder::builder_soft_break(line_builder &builder) {
    const std::size_t split = builder.last_break != std::string_view::npos &&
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

void text_layout_builder::builder_push_unit(line_builder &builder,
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

bool text_layout_builder::builder_next_unit(line_builder &builder,
                                            line_unit &unit) {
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

    const utf8_codepoint decoded = utf8_decode(builder.text, builder.cursor);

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

float text_layout_builder::builder_line_height(const line_builder &builder) {
    return builder.style->line_height > 0.0F
               ? builder.style->line_height
               : builder.state->natural_line_height(builder.face, builder.size);
}

void text_layout_builder::builder_finish(line_builder &builder) {
    builder_emit_line(builder, builder.text.size(), builder.line_width);

    if (builder.ellipsis && !builder.wrap && builder.limit > 0.0F) {
        std::string &line = builder.out->lines.back();

        if (builder.out->line_widths.back() > builder.limit && !line.empty()) {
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

    builder.out->height =
        (line_count * line_height) + (gap * std::max(0.0F, line_count - 1.0F));
}

void text_layout_builder::build_lines(text_engine_state &state,
                                      std::string_view text,
                                      const text_style &style, float width,
                                      bool wrap, bool ellipsis,
                                      text_layout &out) {
    line_builder builder =
        make_line_builder(state, text, style, width, wrap, ellipsis, out);

    line_unit unit;

    while (builder_next_unit(builder, unit)) {
        builder_push_unit(builder, unit);
    }

    builder_finish(builder);
}
} // namespace manotete::engine::ui::text_detail
