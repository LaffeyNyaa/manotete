#include "mano/engine/ui/text_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "mano/engine/core/hash.h"
#include "mano/engine/core/utf8.h"
#include "mano/engine/ui/text_engine_state.h"
#include "mano/engine/ui/text_unicode.h"

namespace mano::engine::ui::text_detail {

namespace {

using core::utf8_codepoint;
using core::utf8_decode;

std::uint64_t layout_key(std::string_view text,
                         std::span<const std::int32_t> fields) {
    const std::uint64_t hash = core::fnv1a(text);

    return core::fnv1a(fields.data(), fields.size() * sizeof(std::int32_t),
                       hash);
}

void build_lines(text_engine_state &state, std::string_view text,
                 const text_style &style, float width, bool wrap, bool ellipsis,
                 text_layout &out) {
    out.lines.clear();
    out.line_widths.clear();
    out.line_starts.clear();
    out.width = 0.0f;
    out.height = 0.0f;

    const font_face face = state.rasterizer.canonical_face(style.face);
    const float size = static_cast<float>(style.size);
    const float limit = width > 0.0f ? width : 0.0f;

    std::size_t consumed = 0;
    std::size_t line_start = 0;
    std::size_t line_begin = 0;
    std::size_t cursor = 0;
    float line_width = 0.0f;
    float break_width = 0.0f;
    std::size_t last_break = std::string_view::npos;

    while (cursor < text.size()) {
        if (text[cursor] == '\n') {
            out.lines.emplace_back(
                text.substr(line_begin, cursor - line_begin));

            out.line_widths.push_back(line_width);
            out.line_starts.push_back(line_start);
            out.width = std::max(out.width, line_width);

            ++cursor;
            line_begin = cursor;
            ++consumed;
            line_start = consumed;
            line_width = 0.0f;
            last_break = std::string_view::npos;
            continue;
        }

        const utf8_codepoint decoded = utf8_decode(text, cursor);
        const std::size_t next = cursor + decoded.length;
        const float advance = advance_of(state, face, decoded.code, size);
        const bool space = decoded.code == 0x20u;

        if (wrap && limit > 0.0f && line_width + advance > limit &&
            cursor > line_begin) {
            const std::size_t split =
                last_break != std::string_view::npos && last_break > line_begin
                    ? last_break
                    : cursor;

            const float emitted = split == cursor ? line_width : break_width;

            out.lines.emplace_back(text.substr(line_begin, split - line_begin));
            out.line_widths.push_back(emitted);
            out.line_starts.push_back(line_start);
            out.width = std::max(out.width, emitted);

            const std::size_t overflow = cursor;

            line_begin = split;

            while (line_begin < text.size() && text[line_begin] == ' ') {
                ++line_begin;
            }

            if (line_begin < overflow) {
                std::size_t tail = 0;

                for (std::size_t probe = line_begin; probe < overflow;) {
                    probe += utf8_decode(text, probe).length;
                    ++tail;
                }

                consumed -= tail;
            } else {
                consumed += line_begin - overflow;
            }

            cursor = line_begin;
            line_start = consumed;
            line_width = 0.0f;
            last_break = std::string_view::npos;
            continue;
        }

        line_width += advance;
        ++consumed;

        if (space) {
            last_break = next;
            break_width = line_width;
        } else if (is_wide(decoded.code)) {
            last_break = cursor;
            break_width = line_width - advance;
        }

        cursor = next;
    }

    out.lines.emplace_back(text.substr(line_begin));
    out.line_widths.push_back(line_width);
    out.line_starts.push_back(line_start);
    out.width = std::max(out.width, line_width);

    if (ellipsis && !wrap && limit > 0.0f) {
        std::string &line = out.lines.back();

        if (out.line_widths.back() > limit && !line.empty()) {
            float visible = 0.0f;
            std::size_t end = 0;

            const float ellipsis_width =
                advance_of(state, face, ellipsis_codepoint, size);

            while (end < line.size()) {
                const utf8_codepoint decoded = utf8_decode(line, end);

                const float advance =
                    advance_of(state, face, decoded.code, size);

                if (visible + advance + ellipsis_width > limit) {
                    break;
                }

                visible += advance;
                end += decoded.length;
            }

            std::string shortened = line.substr(0, end);

            shortened.append(ellipsis_text);
            out.lines.back() = std::move(shortened);
            out.line_widths.back() = visible + ellipsis_width;
            out.width = std::min(limit, visible + ellipsis_width);
        }
    }

    const float line_height = style.line_height > 0.0f
                                  ? style.line_height
                                  : natural_line_height(state, face, size);

    const float gap = style.line_gap;
    const float line_count = static_cast<float>(out.lines.size());

    out.height =
        line_count * line_height + gap * std::max(0.0f, line_count - 1.0f);
}

} // namespace

const text_layout &get_layout(text_engine_state &state, std::string_view text,
                              const text_style &style, float width, bool wrap,
                              bool ellipsis) {
    const std::int32_t fields[] = {
        static_cast<std::int32_t>(style.size),
        static_cast<std::int32_t>(style.face),
        static_cast<std::int32_t>(style.align),
        wrap ? 1 : 0,
        ellipsis ? 1 : 0,
        static_cast<std::int32_t>(std::lround(style.line_height * 4.0f)),
        static_cast<std::int32_t>(std::lround(style.line_gap * 4.0f)),
        static_cast<std::int32_t>(std::lround(width * 4.0f)),
    };

    const std::uint64_t key = layout_key(text, fields);
    auto &layouts = state.layouts;
    const auto cached = layouts.find(key);

    if (cached != layouts.end()) {
        cached->second.used = ++state.layout_clock;

        return cached->second;
    }

    if (static_cast<int>(layouts.size()) >= maximum_cache_entries) {
        const auto oldest =
            std::min_element(layouts.begin(), layouts.end(),
                             [](const auto &left, const auto &right) {
                                 return left.second.used < right.second.used;
                             });

        layouts.erase(oldest);
    }

    text_layout built;

    build_lines(state, text, style, width, wrap, ellipsis, built);
    built.used = ++state.layout_clock;

    return layouts.emplace(key, std::move(built)).first->second;
}

} // namespace mano::engine::ui::text_detail
