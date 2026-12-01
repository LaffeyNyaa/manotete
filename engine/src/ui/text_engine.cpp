#include "mano/engine/ui/text_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "font_set.h"
#include "glyph_key.h"
#include "text_atlas.h"
#include "text_prebaker.h"
#include "text_rasterizer.h"
#include "text_unicode.h"

namespace mano::engine::ui {

namespace {

constexpr int maximum_cache_entries = 1024;
constexpr float wide_line_ratio = 1.2f;

/** Em of slack added above and below a line that may be skipped whole, because
    a glyph bitmap can stick out of its line box. */
constexpr float line_band_slack = 2.0f;

constexpr std::size_t pack_batch_size = 32;
constexpr std::uint64_t glyph_pack_budget_microseconds = 800;
constexpr std::uint32_t ellipsis_codepoint = 0x2026u;

/** The faces every glyph is baked for up front. */
constexpr font_face baked_faces[] = {font_face::Body, font_face::Title};

/** Symbols the interface can print besides the localized text itself. */
constexpr std::string_view interface_symbols =
    "×÷±°·—–…‘’“”«»※←→↑↓▲▼◀▶●○■□★☆✓～";

using text_detail::decode_utf8;
using text_detail::is_wide;

std::size_t codepoint_count(std::string_view line) {
    std::size_t count = 0;

    for (std::size_t cursor = 0; cursor < line.size(); ++count) {
        std::uint32_t codepoint = 0;

        cursor = decode_utf8(line, cursor, codepoint);
    }

    return count;
}

struct layout {
    std::vector<std::string> lines;
    float width = 0.0f;
    float height = 0.0f;
};

struct style_key {
    int size = 18;
    int face = 0;
    int align = 0;
    bool wrap = false;
    bool ellipsis = false;
    int line_height = 0;
    int line_gap = 0;
    int width = 0;
};

} // namespace

struct text_engine::impl {
    std::shared_ptr<const font_set> fonts;
    text_rasterizer rasterizer;
    text_atlas atlas;
    text_prebaker prebaker;
    std::unordered_map<std::uint64_t, text_glyph> glyphs;
    std::unordered_map<std::uint64_t, layout> layouts;
    std::vector<std::uint32_t> prebake_codepoints;
    float scale = 1.0f;
    std::size_t prebake_total = 0;
    std::size_t prebake_done = 0;
    bool atlas_full = false;

    explicit impl(gpu::renderer &target)
        : fonts(std::make_shared<font_set>(load_font_set())), rasterizer(fonts),
          atlas(target),
          prebaker(
              std::clamp(static_cast<int>(std::thread::hardware_concurrency()) -
                             1,
                         1, 4),
              fonts) {}

    text_glyph &store(baked_glyph &&baked);
    text_glyph &bake(font_face face, std::uint32_t codepoint);
    text_glyph &bake_now(font_face face, std::uint32_t codepoint);

    float advance_of(font_face face, std::uint32_t codepoint, float size) {
        return bake(face, codepoint).advance * size;
    }

    void drain(std::uint64_t budget_microseconds);
    void rebuild_atlas();
    void queue_prebake();

    float natural_line_height(font_face face, float size) const {
        const float height =
            (rasterizer.ascent_em(face) + rasterizer.descent_em(face)) * size;

        return std::max(height, size * wide_line_ratio);
    }

    std::uint64_t layout_key(std::string_view text, const style_key &key) const;

    const layout &get_layout(std::string_view text, const text_style &style,
                             float width, bool wrap, bool ellipsis);

    void build_lines(std::string_view text, const text_style &style,
                     float width, bool wrap, bool ellipsis, layout &out);
};

text_glyph &text_engine::impl::store(baked_glyph &&baked) {
    const std::uint64_t key = glyph_key(baked.face, baked.codepoint);
    const auto cached = glyphs.find(key);

    text_glyph *placeholder = nullptr;

    if (cached != glyphs.end()) {
        const text_glyph &existing = cached->second;

        if (existing.visible || !baked.visible) {
            return cached->second;
        }

        placeholder = &cached->second;
    }

    text_glyph glyph;
    glyph.advance = baked.advance;

    if (!baked.visible) {
        if (placeholder != nullptr) {
            return *placeholder;
        }

        return glyphs.emplace(key, std::move(glyph)).first->second;
    }

    int page = 0;
    int x = 0;
    int y = 0;

    if (!atlas.reserve(baked.texel_width, baked.texel_height, page, x, y)) {
        // Only a glyph that could fit a fresh page is worth retrying; one that
        // is larger than a page would fail the same way on every rebuild, and
        // must not clear a rebuild another glyph already asked for.
        atlas_full = atlas_full ||
                     text_atlas::holds(baked.texel_width, baked.texel_height);

        if (placeholder != nullptr) {
            return *placeholder;
        }

        return glyphs.emplace(key, std::move(glyph)).first->second;
    }

    atlas.upload(page, x, y, baked.texel_width, baked.texel_height,
                 baked.texels.data());

    const float size = static_cast<float>(text_atlas::page_size);

    glyph.page = page;
    glyph.u0 = static_cast<float>(x) / size;
    glyph.v0 = static_cast<float>(y) / size;
    glyph.u1 = static_cast<float>(x + baked.texel_width) / size;
    glyph.v1 = static_cast<float>(y + baked.texel_height) / size;
    glyph.width = baked.width;
    glyph.height = baked.height;
    glyph.bearing_x = baked.bearing_x;
    glyph.bearing_y = baked.bearing_y;
    glyph.visible = true;

    if (placeholder != nullptr) {
        *placeholder = std::move(glyph);

        return *placeholder;
    }

    return glyphs.emplace(key, std::move(glyph)).first->second;
}

text_glyph &text_engine::impl::bake(font_face face, std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = glyphs.find(key);

    if (cached != glyphs.end()) {
        return cached->second;
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    text_glyph placeholder;
    placeholder.advance = rasterizer.advance_em(face, codepoint);

    prebaker.request(face, codepoint);

    return glyphs.emplace(key, std::move(placeholder)).first->second;
}

text_glyph &text_engine::impl::bake_now(font_face face,
                                        std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = glyphs.find(key);

    if (cached != glyphs.end()) {
        return cached->second;
    }

    baked_glyph baked;

    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5f;

    if (!rasterizer.bake(face, codepoint, baked)) {
        baked.visible = false;
    }

    return store(std::move(baked));
}

std::uint64_t text_engine::impl::layout_key(std::string_view text,
                                            const style_key &key) const {
    // A 64-bit FNV-1a of the text plus the style fields. The cache tops out at
    // a few thousand entries, where a collision is far less likely than a
    // layout being evicted anyway, and it saves an allocation per lookup.
    std::uint64_t hash = 1469598103934665603ull;

    const auto feed = [&hash](std::uint64_t value) {
        for (int shift = 0; shift < 64; shift += 8) {
            hash ^= (value >> shift) & 0xFFull;
            hash *= 1099511628211ull;
        }
    };

    for (const char byte : text) {
        hash ^= static_cast<unsigned char>(byte);
        hash *= 1099511628211ull;
    }

    feed(static_cast<std::uint64_t>(key.size));
    feed(static_cast<std::uint64_t>(key.face));
    feed(static_cast<std::uint64_t>(key.align));
    feed(static_cast<std::uint64_t>(key.wrap ? 1 : 0));
    feed(static_cast<std::uint64_t>(key.ellipsis ? 1 : 0));
    feed(static_cast<std::uint64_t>(key.line_height));
    feed(static_cast<std::uint64_t>(key.line_gap));
    feed(static_cast<std::uint64_t>(key.width));

    return hash;
}

void text_engine::impl::build_lines(std::string_view text,
                                    const text_style &style, float width,
                                    bool wrap, bool ellipsis, layout &out) {
    out.lines.clear();
    out.width = 0.0f;
    out.height = 0.0f;

    const font_face face = rasterizer.canonical_face(style.face);
    const float size = static_cast<float>(style.size);
    const float limit = wrap && width > 0.0f ? width : 0.0f;

    std::size_t line_begin = 0;
    std::size_t cursor = 0;
    float line_width = 0.0f;
    std::size_t last_break = std::string_view::npos;

    while (cursor < text.size()) {
        if (text[cursor] == '\n') {
            out.lines.emplace_back(
                text.substr(line_begin, cursor - line_begin));

            out.width = std::max(out.width, line_width);
            ++cursor;
            line_begin = cursor;
            line_width = 0.0f;
            last_break = std::string_view::npos;
            continue;
        }

        std::uint32_t codepoint = 0;
        const std::size_t next = decode_utf8(text, cursor, codepoint);
        const float advance = advance_of(face, codepoint, size);
        const bool space = codepoint == 0x20u;

        if (limit > 0.0f && line_width + advance > limit &&
            cursor > line_begin) {
            const std::size_t split =
                last_break != std::string_view::npos && last_break > line_begin
                    ? last_break
                    : cursor;

            out.lines.emplace_back(text.substr(line_begin, split - line_begin));
            out.width = std::max(out.width, line_width);
            line_begin = split;

            while (line_begin < text.size() && text[line_begin] == ' ') {
                ++line_begin;
            }

            cursor = line_begin;
            line_width = 0.0f;
            last_break = std::string_view::npos;
            continue;
        }

        line_width += advance;

        if (space) {
            last_break = next;
        } else if (is_wide(codepoint)) {
            last_break = cursor;
        }

        cursor = next;
    }

    out.lines.emplace_back(text.substr(line_begin));
    out.width = std::max(out.width, line_width);

    if (ellipsis && !wrap && limit > 0.0f) {
        std::string &line = out.lines.back();

        if (out.width > limit && !line.empty()) {
            float visible = 0.0f;
            std::size_t end = 0;

            const float ellipsis_width =
                advance_of(face, ellipsis_codepoint, size);

            while (end < line.size()) {
                std::uint32_t codepoint = 0;
                const std::size_t next = decode_utf8(line, end, codepoint);

                const float advance = advance_of(face, codepoint, size);

                if (visible + advance + ellipsis_width > limit) {
                    break;
                }

                visible += advance;
                end = next;
            }

            std::string shortened = line.substr(0, end);

            shortened.append("\xE2\x80\xA6");
            out.lines.back() = std::move(shortened);
            out.width = std::min(limit, visible + ellipsis_width);
        }
    }

    const float line_height = style.line_height > 0.0f
                                  ? style.line_height
                                  : natural_line_height(face, size);

    const float gap = style.line_gap;
    const float line_count = static_cast<float>(out.lines.size());

    out.height =
        line_count * line_height + gap * std::max(0.0f, line_count - 1.0f);
}

const layout &text_engine::impl::get_layout(std::string_view text,
                                            const text_style &style,
                                            float width, bool wrap,
                                            bool ellipsis) {
    style_key key;
    key.size = style.size;
    key.face = static_cast<int>(style.face);
    key.align = static_cast<int>(style.align);
    key.wrap = wrap;
    key.ellipsis = ellipsis;
    key.line_height = static_cast<int>(std::lround(style.line_height * 4.0f));
    key.line_gap = static_cast<int>(std::lround(style.line_gap * 4.0f));
    key.width = static_cast<int>(std::lround(width * 4.0f));

    const std::uint64_t cache_key = layout_key(text, key);
    const auto cached = layouts.find(cache_key);

    if (cached != layouts.end()) {
        return cached->second;
    }

    if (static_cast<int>(layouts.size()) >= maximum_cache_entries) {
        layouts.erase(layouts.begin());
    }

    layout built;
    build_lines(text, style, width, wrap, ellipsis, built);

    const auto inserted =
        layouts.emplace(std::move(cache_key), std::move(built));

    return inserted.first->second;
}

void text_engine::impl::drain(std::uint64_t budget_microseconds) {
    const auto started = std::chrono::steady_clock::now();

    while (true) {
        std::size_t packed = 0;
        baked_glyph baked;

        while (packed < pack_batch_size && prebaker.take(baked)) {
            store(std::move(baked));

            if (prebake_done < prebake_total) {
                ++prebake_done;
            }

            ++packed;
        }

        if (packed == 0) {
            break;
        }

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started)
                .count();

        if (elapsed >= static_cast<long long>(budget_microseconds)) {
            break;
        }
    }
}

void text_engine::impl::queue_prebake() {
    std::vector<std::uint32_t> queue = prebake_codepoints;

    for (std::uint32_t codepoint = 0x20u; codepoint <= 0x7Eu; ++codepoint) {
        queue.push_back(codepoint);
    }

    for (std::size_t offset = 0; offset < interface_symbols.size();) {
        std::uint32_t codepoint = 0;

        offset = decode_utf8(interface_symbols, offset, codepoint);
        queue.push_back(codepoint);
    }

    std::sort(queue.begin(), queue.end());

    queue.erase(std::unique(queue.begin(), queue.end()), queue.end());

    prebake_total = 0;
    prebake_done = 0;

    for (const std::uint32_t codepoint : queue) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = rasterizer.canonical_face(role);

            if (face != role || glyphs.contains(glyph_key(face, codepoint))) {
                continue;
            }

            prebaker.request(face, codepoint);
            ++prebake_total;
        }
    }
}

void text_engine::impl::rebuild_atlas() {
    if (!atlas_full) {
        return;
    }

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    atlas.reset();
    glyphs.clear();
    atlas_full = false;

    // Nothing to re-queue while no page exists; glyphs requested by the frames
    // that follow make the atlas try to open one again.
    if (atlas.page_count() == 0) {
        return;
    }

    queue_prebake();
}

text_engine::text_engine(gpu::renderer &target)
    : impl_(std::make_unique<impl>(target)) {}

text_engine::~text_engine() = default;

text_engine::text_engine(text_engine &&engine) noexcept = default;

text_engine &text_engine::operator=(text_engine &&engine) noexcept = default;

void text_engine::set_scale(float pixels_per_dp) {
    if (pixels_per_dp > 0.0f) {
        impl_->scale = pixels_per_dp;
    }
}

float text_engine::scale() const { return impl_->scale; }

float text_engine::line_height(const text_style &style) const {
    if (style.line_height > 0.0f) {
        return style.line_height;
    }

    const impl &state = *impl_;

    return state.natural_line_height(style.face,
                                     static_cast<float>(style.size));
}

float text_engine::measure(std::string_view text,
                           const text_style &style) const {
    impl &state = const_cast<impl &>(*impl_);
    const layout &built = state.get_layout(text, style, 0.0f, false, false);

    return built.width;
}

float text_engine::measure_height(std::string_view text,
                                  const text_style &style, float width) const {
    impl &state = const_cast<impl &>(*impl_);

    const layout &built =
        state.get_layout(text, style, width, style.wrap, false);

    return built.height;
}

float text_engine::draw(draw_list &out, std::string_view text, const rect &box,
                        const text_style &style) {
    impl &state = *impl_;

    const layout &built =
        state.get_layout(text, style, box.w, style.wrap, style.ellipsis);

    const font_face face = state.rasterizer.canonical_face(style.face);
    const float size = static_cast<float>(style.size);

    const float line_height = style.line_height > 0.0f
                                  ? style.line_height
                                  : state.natural_line_height(face, size);

    const float block_height = built.height;

    float pen_y = box.y + (style.center_vertical
                               ? std::max(0.0f, (box.h - block_height) * 0.5f)
                               : 0.0f);

    const float ascent = state.rasterizer.ascent_em(face) * size;
    const float descent = state.rasterizer.descent_em(face) * size;

    const float line_ascent =
        std::max(0.0f, (line_height - ascent - descent) * 0.5f) + ascent;

    const float line_span = std::max(line_height, ascent + descent);
    const float line_step = line_height + style.line_gap;
    const float band_slack = size * line_band_slack;
    const rect clip_area = out.clip();

    // The reveal counts code points of the whole run, so a typewriter keeps its
    // pacing across wrapped lines while the layout still reserves every glyph.
    std::size_t revealed = 0;
    const bool revealing = style.reveal >= 0.0f;

    for (const std::string &line : built.lines) {
        const float band_top = pen_y - band_slack;
        const float band_bottom = pen_y + line_span + band_slack;
        const bool above = band_bottom <= clip_area.y;
        const bool below = band_top >= clip_area.bottom();

        if (above || below) {
            // Lines advance downward, so the first one past the bottom ends the
            // run; a negative step would break that ordering.
            if (below && line_step > 0.0f) {
                break;
            }

            if (revealing) {
                revealed += codepoint_count(line);
            }

            pen_y += line_step;
            continue;
        }

        float line_width = 0.0f;
        std::size_t cursor = 0;

        while (cursor < line.size()) {
            std::uint32_t codepoint = 0;
            const std::size_t next = decode_utf8(line, cursor, codepoint);

            line_width += state.advance_of(face, codepoint, size);

            cursor = next;
        }

        float pen_x = box.x;

        if (style.align == text_align::Center) {
            pen_x = box.x + (box.w - line_width) * 0.5f;
        } else if (style.align == text_align::Right) {
            pen_x = box.right() - line_width;
        }

        const float baseline = pen_y + line_ascent;

        cursor = 0;

        while (cursor < line.size()) {
            std::uint32_t codepoint = 0;
            const std::size_t next = decode_utf8(line, cursor, codepoint);

            const float reveal_alpha =
                revealing
                    ? std::clamp(style.reveal - static_cast<float>(revealed),
                                 0.0f, 1.0f)
                    : 1.0f;

            if (codepoint != 0x20u && reveal_alpha > 0.0f) {
                const text_glyph &baked = state.bake(face, codepoint);

                if (baked.visible) {
                    const rect target{pen_x + baked.bearing_x * size,
                                      baseline - baked.bearing_y * size,
                                      baked.width * size, baked.height * size};

                    if (!target.intersect(clip_area).empty()) {
                        out.glyph(state.atlas.texture(baked.page), target,
                                  baked.u0, baked.v0, baked.u1, baked.v1,
                                  style.tint.scaled_alpha(reveal_alpha));
                    }
                }
            }

            ++revealed;
            pen_x += state.advance_of(face, codepoint, size);
            cursor = next;
        }

        pen_y += line_step;
    }

    return block_height;
}

void text_engine::elide(std::string_view text, const text_style &style,
                        float width, std::string &out, elide_side side) {
    impl &state = *impl_;

    if (side == elide_side::Start) {
        text_style adjusted = style;
        adjusted.wrap = false;
        adjusted.ellipsis = false;

        if (measure(text, adjusted) <= width || text.empty()) {
            out.assign(text);

            return;
        }

        const font_face face = state.rasterizer.canonical_face(adjusted.face);
        const float size = static_cast<float>(adjusted.size);

        const float ellipsis_width =
            state.advance_of(face, ellipsis_codepoint, size);

        float visible = 0.0f;
        std::size_t begin = text.size();

        while (begin > 0U) {
            std::size_t previous = begin - 1U;

            while (previous > 0U &&
                   (static_cast<unsigned char>(text[previous]) & 0xC0U) ==
                       0x80U) {
                --previous;
            }

            std::uint32_t codepoint = 0;
            decode_utf8(text, previous, codepoint);

            const float advance = state.advance_of(face, codepoint, size);

            if (visible + advance + ellipsis_width > width) {
                break;
            }

            visible += advance;
            begin = previous;
        }

        out.assign("\xE2\x80\xA6");
        out.append(text.substr(begin));

        return;
    }

    text_style adjusted = style;
    adjusted.wrap = false;
    adjusted.ellipsis = true;

    const layout &built = state.get_layout(text, adjusted, width, false, true);

    out.clear();

    for (std::size_t index = 0; index < built.lines.size(); ++index) {
        if (index > 0) {
            out.push_back('\n');
        }

        out.append(built.lines[index]);
    }
}

float text_engine::caret_offset(std::string_view text, const text_style &style,
                                std::size_t byte_offset) {
    impl &state = *impl_;
    const font_face face = state.rasterizer.canonical_face(style.face);
    const float size = static_cast<float>(style.size);

    float position = 0.0f;
    std::size_t cursor = 0;

    while (cursor < text.size() && cursor < byte_offset) {
        std::uint32_t codepoint = 0;
        const std::size_t next = decode_utf8(text, cursor, codepoint);

        position += state.advance_of(face, codepoint, size);
        cursor = next;
    }

    return position;
}

std::size_t text_engine::caret_index(std::string_view text,
                                     const text_style &style, float offset) {
    impl &state = *impl_;
    const font_face face = state.rasterizer.canonical_face(style.face);
    const float size = static_cast<float>(style.size);

    float position = 0.0f;
    std::size_t cursor = 0;

    while (cursor < text.size()) {
        std::uint32_t codepoint = 0;
        const std::size_t next = decode_utf8(text, cursor, codepoint);

        const float advance = state.advance_of(face, codepoint, size);

        if (offset < position + advance * 0.5f) {
            return cursor;
        }

        position += advance;
        cursor = next;
    }

    return text.size();
}

void text_engine::clear() { impl_->layouts.clear(); }

void text_engine::prebake_now(std::span<const std::uint32_t> codepoints) {
    impl &state = *impl_;

    for (const std::uint32_t codepoint : codepoints) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = state.rasterizer.canonical_face(role);

            if (face != role) {
                continue;
            }

            state.bake_now(face, codepoint);
        }
    }
}

void text_engine::begin_prebake(std::span<const std::uint32_t> codepoints) {
    impl &state = *impl_;

    state.prebake_codepoints.assign(codepoints.begin(), codepoints.end());
    state.queue_prebake();
}

float text_engine::prebake_progress() const {
    if (impl_->prebake_total == 0) {
        return 1.0f;
    }

    return static_cast<float>(impl_->prebake_done) /
           static_cast<float>(impl_->prebake_total);
}

bool text_engine::prebake_pending() const {
    return impl_->prebake_done < impl_->prebake_total;
}

void text_engine::advance_prebake(std::uint64_t budget_microseconds) {
    impl_->drain(budget_microseconds);
}

void text_engine::begin_frame() {
    impl &state = *impl_;

    state.rebuild_atlas();
    state.drain(glyph_pack_budget_microseconds);
}

} // namespace mano::engine::ui
