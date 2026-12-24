#include "manotete/engine/ui/text_engine.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"

namespace manotete::engine::ui {
namespace {
using core::utf8_codepoint;
using core::utf8_decode;
using core::utf8_previous;

using text_detail::baked_faces;
using text_detail::ellipsis_codepoint;
using text_detail::ellipsis_text;
using text_detail::text_engine_state;
using text_detail::text_layout;

/// Em of slack added above and below a line that may be skipped whole, because
/// a glyph bitmap can stick out of its line box.
constexpr float line_band_slack = 2.0F;

/// TU-local drawing helpers for one baked text line.
struct paint_line_helpers {
    /// Paints one line of glyphs into a draw list, baking missing glyphs on
    /// demand.
    /// @param out Draw list receiving glyph quads.
    /// @param state Text engine state owning the glyph atlas and bake cache.
    /// @param face Font face used for this line.
    /// @param size Scaled font size in pixels.
    /// @param box Line box in logical coordinates.
    /// @param style Style controlling alignment, reveal and tint.
    /// @param revealing Whether the line is subject to reveal progression.
    /// @param clip_area Clip rectangle in logical coordinates.
    /// @param line UTF-8 text of the line.
    /// @param line_width Measured width of the line.
    /// @param revealed Running count of revealed glyphs, advanced in place.
    /// @param baseline Baseline Y coordinate in logical coordinates.
    /// @throws std::bad_alloc When atlas growth or glyph baking cannot
    /// allocate.
    static void paint_line(draw_list &out, text_engine_state &state,
                           font_face face, float size, const rect &box,
                           const text_style &style, bool revealing,
                           const rect &clip_area, const std::string &line,
                           float line_width, std::size_t &revealed,
                           float baseline) {
        float pen_x = box.x;

        if (style.align == text_align::Center) {
            pen_x = box.x + ((box.w - line_width) * 0.5F);
        } else if (style.align == text_align::Right) {
            pen_x = box.right() - line_width;
        }

        std::size_t cursor = 0;

        while (cursor < line.size()) {
            const utf8_codepoint decoded = utf8_decode(line, cursor);
            const text_glyph &glyph = state.bake_glyph(face, decoded.code);

            const float reveal_alpha =
                revealing
                    ? std::clamp(style.reveal - static_cast<float>(revealed),
                                 0.0F, 1.0F)
                    : 1.0F;

            if (decoded.code != 0x20U && reveal_alpha > 0.0F && glyph.visible) {
                const rect target{
                    .x = pen_x + (glyph.bearing_x * size),
                    .y = baseline - (glyph.bearing_y * size),
                    .w = glyph.width * size,
                    .h = glyph.height * size,
                };

                if (!target.intersect(clip_area).empty()) {
                    out.glyph(state.atlas.texture(glyph.page), target, glyph.u0,
                              glyph.v0, glyph.u1, glyph.v1,
                              style.tint.scaled_alpha(reveal_alpha));
                }
            }

            ++revealed;
            pen_x += glyph.advance * size;
            cursor += decoded.length;
        }
    }
};
} // namespace

struct text_engine::impl {
    explicit impl(gpu::renderer &target)
        : state(
              text_detail::text_engine_state::make_text_engine_state(target)) {}

    text_detail::text_engine_state state;
};

text_engine::text_engine(gpu::renderer &target)
    : impl_(std::make_unique<impl>(target)) {}

text_engine::~text_engine() = default;

text_engine::text_engine(text_engine &&engine) noexcept = default;

text_engine &text_engine::operator=(text_engine &&engine) noexcept = default;

void text_engine::set_scale(float pixels_per_dp) {
    if (pixels_per_dp > 0.0F) {
        impl_->state.scale = pixels_per_dp;
    }
}

float text_engine::scale() const { return impl_->state.scale; }

float text_engine::line_height(const text_style &style) const {
    if (style.line_height > 0.0F) {
        return style.line_height;
    }

    return impl_->state.natural_line_height(style.face,
                                            static_cast<float>(style.size));
}

float text_engine::measure(std::string_view text,
                           const text_style &style) const {
    const std::shared_ptr<const text_layout> built =
        impl_->state.get_layout(text, style, 0.0F, false, false);

    return built->width;
}

float text_engine::measure_height(std::string_view text,
                                  const text_style &style, float width) const {
    const std::shared_ptr<const text_layout> built =
        impl_->state.get_layout(text, style, width, style.wrap, false);

    return built->height;
}

std::shared_ptr<const text_detail::text_layout>
text_engine::layout(std::string_view text, const text_style &style,
                    float width) const {
    return impl_->state.get_layout(text, style, width, style.wrap,
                                   style.ellipsis);
}

float text_engine::draw(draw_list &out, std::string_view text, const rect &box,
                        const text_style &style) {
    text_engine_state &state = impl_->state;

    const std::shared_ptr<const text_layout> built =
        state.get_layout(text, style, box.w, style.wrap, style.ellipsis);

    const font_face face = state.rasterizer.canonical_face(style.face);
    const auto size = static_cast<float>(style.size);

    const float line_height = style.line_height > 0.0F
                                  ? style.line_height
                                  : state.natural_line_height(face, size);

    const float block_height = built->height;

    float pen_y = box.y + (style.center_vertical
                               ? std::max(0.0F, (box.h - block_height) * 0.5F)
                               : 0.0F);

    const float ascent = state.rasterizer.ascent_em(face) * size;
    const float descent = state.rasterizer.descent_em(face) * size;

    const float line_ascent =
        std::max(0.0F, (line_height - ascent - descent) * 0.5F) + ascent;

    const float line_span = std::max(line_height, ascent + descent);
    const float line_step = line_height + style.line_gap;
    const float band_slack = size * line_band_slack;
    const rect clip_area = out.clip();

    const bool revealing = style.reveal >= 0.0F;

    std::size_t revealed = 0;

    for (std::size_t index = 0; index < built->lines.size(); ++index) {
        const std::string &line = built->lines.at(index);

        revealed = built->line_starts.at(index);

        const float band_top = pen_y - band_slack;
        const float band_bottom = pen_y + line_span + band_slack;
        const bool above = band_bottom <= clip_area.y;
        const bool below = band_top >= clip_area.bottom();

        if (above || below) {
            // Lines advance downward, so the first one past the bottom ends the
            // run; a negative step would break that ordering.
            if (below && line_step > 0.0F) {
                break;
            }

            pen_y += line_step;
            continue;
        }

        const float baseline = pen_y + line_ascent;

        paint_line_helpers::paint_line(
            out, state, face, size, box, style, revealing, clip_area, line,
            built->line_widths.at(index), revealed, baseline);

        pen_y += line_step;
    }

    return block_height;
}

void text_engine::elide(std::string_view text, const text_style &style,
                        float width, std::string &out, elide_side side) {
    text_engine_state &state = impl_->state;

    if (side == elide_side::Start) {
        text_style adjusted = style;

        adjusted.wrap = false;
        adjusted.ellipsis = false;

        if (measure(text, adjusted) <= width || text.empty()) {
            out.assign(text);
            return;
        }

        const font_face face = state.rasterizer.canonical_face(adjusted.face);
        const auto size = static_cast<float>(adjusted.size);

        const float ellipsis_width =
            state.advance_of(face, ellipsis_codepoint, size);

        float visible = 0.0F;
        std::size_t begin = text.size();

        while (begin > 0U) {
            const std::size_t previous = utf8_previous(text, begin);
            const utf8_codepoint decoded = utf8_decode(text, previous);

            const float advance = state.advance_of(face, decoded.code, size);

            if (visible + advance + ellipsis_width > width) {
                break;
            }

            visible += advance;
            begin = previous;
        }

        out.assign(ellipsis_text.data(), ellipsis_text.size());
        out.append(text.substr(begin));

        return;
    }

    text_style adjusted = style;

    adjusted.wrap = false;
    adjusted.ellipsis = true;

    const std::shared_ptr<const text_layout> built =
        state.get_layout(text, adjusted, width, false, true);

    out.clear();

    for (std::size_t index = 0; index < built->lines.size(); ++index) {
        if (index > 0) {
            out.push_back('\n');
        }

        out.append(built->lines.at(index));
    }
}

float text_engine::caret_offset(std::string_view text, const text_style &style,
                                std::size_t byte_offset) {
    text_engine_state &state = impl_->state;
    const font_face face = state.rasterizer.canonical_face(style.face);
    const auto size = static_cast<float>(style.size);

    float position = 0.0F;
    std::size_t cursor = 0;

    while (cursor < text.size() && cursor < byte_offset) {
        const utf8_codepoint decoded = utf8_decode(text, cursor);
        position += state.advance_of(face, decoded.code, size);
        cursor += decoded.length;
    }

    return position;
}

std::size_t text_engine::caret_index(std::string_view text,
                                     const text_style &style, float offset) {
    text_engine_state &state = impl_->state;
    const font_face face = state.rasterizer.canonical_face(style.face);
    const auto size = static_cast<float>(style.size);

    float position = 0.0F;
    std::size_t cursor = 0;

    while (cursor < text.size()) {
        const utf8_codepoint decoded = utf8_decode(text, cursor);

        const float advance = state.advance_of(face, decoded.code, size);

        if (offset < position + (advance * 0.5F)) {
            return cursor;
        }

        position += advance;
        cursor += decoded.length;
    }

    return text.size();
}

void text_engine::clear() { impl_->state.layouts.clear(); }

void text_engine::prebake_now(std::span<const std::uint32_t> codepoints) {
    text_engine_state &state = impl_->state;

    for (const std::uint32_t codepoint : codepoints) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = state.rasterizer.canonical_face(role);

            if (face != role) {
                continue;
            }

            state.bake_glyph_now(face, codepoint);
        }
    }
}

void text_engine::begin_prebake(std::span<const std::uint32_t> codepoints) {
    text_engine_state &state = impl_->state;
    state.prebake_codepoints.assign(codepoints.begin(), codepoints.end());
    state.queue_prebake();
}

float text_engine::prebake_progress() const {
    const text_engine_state &state = impl_->state;

    if (state.prebake_total == 0) {
        return 1.0F;
    }

    return static_cast<float>(state.prebake_done) /
           static_cast<float>(state.prebake_total);
}

bool text_engine::prebake_pending() const {
    const text_engine_state &state = impl_->state;
    return state.prebake_done < state.prebake_total;
}

bool text_engine::prebake_cached() const {
    return impl_->state.bake_cache.ready;
}

void text_engine::advance_prebake(std::uint64_t budget_microseconds) {
    impl_->state.drain_glyphs(budget_microseconds);
}

void text_engine::begin_frame() {
    text_engine_state &state = impl_->state;
    state.rebuild_atlas();
    state.drain_glyphs(text_detail::glyph_pack_budget_microseconds);
}
} // namespace manotete::engine::ui
