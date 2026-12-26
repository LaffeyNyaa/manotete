#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_bake_store.h"
#include "manotete/engine/ui/glyph_cache.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_engine_state.h"

namespace manotete::engine::ui::text_detail {
namespace {
/// Symbols the interface can print besides the localized text itself.
constexpr std::string_view interface_symbols =
    "×÷±°·—–…‘’“”«»※←→↑↓▲▼◀▶●○■□★☆✓～";

using core::utf8_codepoint;
using core::utf8_decode;
} // namespace

text_engine_state
text_engine_state::make_text_engine_state(gpu::renderer &target) {
    const auto fonts = std::make_shared<font_set>(load_font_set());

    const int workers = std::clamp(
        static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);

    return text_engine_state{
        .rasterizer = text_rasterizer(fonts),
        .atlas = text_atlas(target),
        .prebaker = text_prebaker(workers, fonts),
        .bake_cache = detail::font_bake_store::make_cache(*fonts),
        .glyphs = {},
        .glyph_used = {},
        .glyph_clock = 0,

        .layouts = {},
        .prebake_codepoints = {},

        .scale = 1.0F,
        .prebake_total = 0,
        .prebake_done = 0,
        .layout_clock = 0,
        .atlas_full = false,
    };
}

text_glyph &text_engine_state::store_glyph(const baked_glyph &baked) {
    auto &state = *this;
    return glyph_cache::store_baked_glyph(state, baked, nullptr);
}

// The rvalue is consumed through `steal` inside the cache; the caller only
// hands over its address so the texels can move once the bake is kept.
// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
text_glyph &text_engine_state::store_glyph(baked_glyph &&baked) {
    auto &state = *this;
    return glyph_cache::store_baked_glyph(state, baked, &baked);
}

text_glyph &text_engine_state::bake_glyph(font_face face,
                                          std::uint32_t codepoint) {
    auto &state = *this;
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        glyph_cache::stamp_glyph(state, key);
        return cached->second;
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    text_glyph placeholder;

    placeholder.advance = state.rasterizer.advance_em(face, codepoint);

    state.prebaker.request(face, codepoint);

    const auto stored = state.glyphs.emplace(key, placeholder).first;

    glyph_cache::stamp_glyph(state, key);

    glyph_cache::prune_glyphs(state);

    return stored->second;
}

text_glyph &text_engine_state::bake_glyph_now(font_face face,
                                              std::uint32_t codepoint) {
    auto &state = *this;
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        glyph_cache::stamp_glyph(state, key);
        return cached->second;
    }

    baked_glyph baked;

    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5F;

    if (!state.rasterizer.bake(face, codepoint, baked)) {
        baked.visible = false;
    }

    return store_glyph(std::move(baked));
}

float text_engine_state::advance_of(font_face face, std::uint32_t codepoint,
                                    float size) {
    return bake_glyph(face, codepoint).advance * size;
}

float text_engine_state::natural_line_height(font_face face, float size) const {
    const float height =
        (rasterizer.ascent_em(face) + rasterizer.descent_em(face)) * size;

    return std::max(height, size * wide_line_ratio);
}

void text_engine_state::drain_glyphs(std::uint64_t budget_microseconds) {
    auto &state = *this;
    const auto started = std::chrono::steady_clock::now();

    while (true) {
        std::size_t packed = 0;

        while (packed < pack_batch_size) {
            std::optional<baked_glyph> taken = state.prebaker.take();

            if (!taken.has_value()) {
                break;
            }

            store_glyph(std::move(*taken));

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

    glyph_cache::settle_bake_cache(state);
}

void text_engine_state::queue_prebake() {
    auto &state = *this;
    std::vector<std::uint32_t> queue = state.prebake_codepoints;

    std::ranges::copy(std::views::iota(0x20U, 0x7FU),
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

    font_bake_cache &cache = state.bake_cache;
    std::size_t applied = 0;

    for (const std::uint32_t codepoint : queue) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = state.rasterizer.canonical_face(role);
            const std::uint64_t key = glyph_key(face, codepoint);

            if (face != role || state.glyphs.contains(key)) {
                continue;
            }

            if (!cache.finalized) {
                cache.wanted.insert(key);
            }

            // A cached glyph reaches the atlas synchronously during the
            // startup call, before anything is on screen, so the upload costs
            // no frame the player would otherwise watch.
            const auto stored = cache.entries.find(key);

            if (stored != cache.entries.end()) {
                store_glyph(stored->second);
                ++applied;
                continue;
            }

            state.prebaker.request(face, codepoint);
            ++state.prebake_total;
        }
    }

    cache.ready = cache.disk_hit && !cache.dirty && state.prebake_total == 0U &&
                  applied > 0U && !state.atlas_full;

    glyph_cache::settle_bake_cache(state);
}

void text_engine_state::rebuild_atlas() {
    auto &state = *this;

    if (!state.atlas_full) {
        return;
    }

    // A reset drops every rect, so no cached entry survives it; the hot half of
    // the working set is what comes back, queued through the same budgeted
    // drain as any other bake, instead of the whole startup table at once.
    const std::vector<std::uint64_t> hot = glyph_cache::hottest_glyphs(state);

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    state.atlas.reset();
    state.glyphs.clear();
    state.glyph_used.clear();
    state.atlas_full = false;

    // Nothing to re-queue while no page exists; glyphs requested by the frames
    // that follow make the atlas try to open one again.
    if (state.atlas.page_count() == 0) {
        return;
    }

    for (const std::uint64_t key : hot) {
        const auto face =
            static_cast<font_face>(static_cast<std::uint8_t>(key >> 32U));

        const auto codepoint = static_cast<std::uint32_t>(key);

        state.prebaker.request(face, codepoint);
        ++state.prebake_total;
    }
}
} // namespace manotete::engine::ui::text_detail
