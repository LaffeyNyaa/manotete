#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <ranges>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_engine_state.h"

namespace manotete::engine::ui::text_detail {
namespace {
/** Symbols the interface can print besides the localized text itself. */
constexpr std::string_view interface_symbols =
    "×÷±°·—–…‘’“”«»※←→↑↓▲▼◀▶●○■□★☆✓～";

using core::utf8_codepoint;
using core::utf8_decode;
} // namespace

text_engine_state make_text_engine_state(gpu::renderer &target) {
    const auto fonts = std::make_shared<font_set>(load_font_set());

    const int workers = std::clamp(
        static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);

    return text_engine_state{.rasterizer = text_rasterizer(fonts),
                             .atlas = text_atlas(target),
                             .prebaker = text_prebaker(workers, fonts),
                             .glyphs = {},

                             .layouts = {},
                             .prebake_codepoints = {},

                             .scale = 1.0f,
                             .prebake_total = 0,
                             .prebake_done = 0,
                             .layout_clock = 0,
                             .atlas_full = false};
}

text_glyph &store_glyph(text_engine_state &state, baked_glyph &&baked) {
    const std::uint64_t key = glyph_key(baked.face, baked.codepoint);
    auto &glyphs = state.glyphs;
    const auto cached = glyphs.find(key);

    text_glyph *placeholder = nullptr;

    if (cached != glyphs.end()) {
        if (cached->second.visible || !baked.visible) {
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

    atlas_slot slot;

    if (!state.atlas.reserve(baked.texel_width, baked.texel_height, slot)) {
        // Only a glyph that could fit a fresh page is worth retrying; one that
        // is larger than a page would fail the same way on every rebuild, and
        // must not clear a rebuild another glyph already asked for.
        state.atlas_full =
            state.atlas_full ||
            text_atlas::holds(baked.texel_width, baked.texel_height);

        if (placeholder != nullptr) {
            return *placeholder;
        }

        return glyphs.emplace(key, std::move(glyph)).first->second;
    }

    state.atlas.upload(slot, baked.texel_width, baked.texel_height,
                       baked.texels.data());

    const auto size = static_cast<float>(text_atlas::page_size);

    glyph.page = slot.page;
    glyph.u0 = static_cast<float>(slot.x) / size;
    glyph.v0 = static_cast<float>(slot.y) / size;
    glyph.u1 = static_cast<float>(slot.x + baked.texel_width) / size;
    glyph.v1 = static_cast<float>(slot.y + baked.texel_height) / size;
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

text_glyph &bake_glyph(text_engine_state &state, font_face face,
                       std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        return cached->second;
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    text_glyph placeholder;

    placeholder.advance = state.rasterizer.advance_em(face, codepoint);

    state.prebaker.request(face, codepoint);

    return state.glyphs.emplace(key, std::move(placeholder)).first->second;
}

text_glyph &bake_glyph_now(text_engine_state &state, font_face face,
                           std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        return cached->second;
    }

    baked_glyph baked;

    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5f;

    if (!state.rasterizer.bake(face, codepoint, baked)) {
        baked.visible = false;
    }

    return store_glyph(state, std::move(baked));
}

float advance_of(text_engine_state &state, font_face face,
                 std::uint32_t codepoint, float size) {
    return bake_glyph(state, face, codepoint).advance * size;
}

float natural_line_height(const text_engine_state &state, font_face face,
                          float size) {
    const float height =
        (state.rasterizer.ascent_em(face) + state.rasterizer.descent_em(face)) *
        size;

    return std::max(height, size * wide_line_ratio);
}

void drain_glyphs(text_engine_state &state, std::uint64_t budget_microseconds) {
    const auto started = std::chrono::steady_clock::now();

    while (true) {
        std::size_t packed = 0;
        baked_glyph baked;

        while (packed < pack_batch_size && state.prebaker.take(baked)) {
            store_glyph(state, std::move(baked));

            if (state.prebake_done < state.prebake_total) {
                ++state.prebake_done;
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

        if (std::cmp_greater_equal(elapsed, budget_microseconds)) {
            break;
        }
    }
}

void queue_prebake(text_engine_state &state) {
    std::vector<std::uint32_t> queue = state.prebake_codepoints;

    std::ranges::copy(std::views::iota(0x20u, 0x7Fu),
                      std::back_inserter(queue));

    for (std::size_t offset = 0; offset < interface_symbols.size();) {
        const utf8_codepoint decoded = utf8_decode(interface_symbols, offset);

        queue.push_back(decoded.code);
        offset += decoded.length;
    }

    std::ranges::sort(queue);
    queue.erase(std::ranges::unique(queue).begin(), queue.end());

    state.prebake_total = 0;
    state.prebake_done = 0;

    for (const std::uint32_t codepoint : queue) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = state.rasterizer.canonical_face(role);

            if (face != role ||
                state.glyphs.contains(glyph_key(face, codepoint))) {
                continue;
            }

            state.prebaker.request(face, codepoint);
            ++state.prebake_total;
        }
    }
}

void rebuild_atlas(text_engine_state &state) {
    if (!state.atlas_full) {
        return;
    }

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    state.atlas.reset();
    state.glyphs.clear();
    state.atlas_full = false;

    // Nothing to re-queue while no page exists; glyphs requested by the frames
    // that follow make the atlas try to open one again.
    if (state.atlas.page_count() == 0) {
        return;
    }

    queue_prebake(state);
}
} // namespace manotete::engine::ui::text_detail
