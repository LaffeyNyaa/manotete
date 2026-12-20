#ifndef MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_H
#define MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_atlas.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_prebaker.h"
#include "manotete/engine/ui/text_rasterizer.h"

namespace manotete::engine::ui::text_detail {
inline constexpr std::size_t pack_batch_size = 32;
inline constexpr std::uint64_t glyph_pack_budget_microseconds = 800;

/// The faces every glyph is baked for up front; a device without a distinct
/// title face collapses the two roles into one.
inline constexpr std::array<font_face, 2> baked_faces{
    font_face::Body,
    font_face::Title,
};

/// One cached layout with the clock reading of its last use. The layout is
/// shared with callers, so evicting this entry cannot dangle a layout that a
/// caller still reads.
struct layout_cache_entry {
    std::shared_ptr<const text_layout> layout;
    std::uint64_t used = 0;
};

/// The live state of one text engine: the glyph cache and atlas, the queued
/// background bakes and the layout cache.
struct text_engine_state {
    text_rasterizer rasterizer;
    text_atlas atlas;
    text_prebaker prebaker;
    font_bake_cache bake_cache;
    std::unordered_map<std::uint64_t, text_glyph> glyphs;

    /// The clock reading of each cached glyph's last use and the tick those
    /// readings come from: pruning `glyphs` to a bounded hot set is what keeps
    /// a full atlas from re-baking every startup glyph in one spike.
    std::unordered_map<std::uint64_t, std::uint64_t> glyph_used;

    std::uint64_t glyph_clock = 0;
    std::unordered_map<std::uint64_t, layout_cache_entry> layouts;
    std::vector<std::uint32_t> prebake_codepoints;
    float scale = 1.0F;
    std::size_t prebake_total = 0;
    std::size_t prebake_done = 0;
    std::uint64_t layout_clock = 0;
    bool atlas_full = false;
};

/// Builds the state a text engine owns: it reads the shared font set once and
/// starts the background glyph bakers.
text_engine_state make_text_engine_state(gpu::renderer &target);

/// Adds one baked glyph to the cache and the atlas: a glyph already held as an
/// invisible placeholder is replaced only by a visible bake, never the other
/// way round.
text_glyph &store_glyph(text_engine_state &state, const baked_glyph &baked);

/// The same store for a glyph the caller is done with: the startup save takes
/// its texels by move instead of copying the whole bake into the cache.
text_glyph &store_glyph(text_engine_state &state, baked_glyph &&baked);

text_glyph &bake_glyph(text_engine_state &state, font_face face,
                       std::uint32_t codepoint);

text_glyph &bake_glyph_now(text_engine_state &state, font_face face,
                           std::uint32_t codepoint);

float advance_of(text_engine_state &state, font_face face,
                 std::uint32_t codepoint, float size);

float natural_line_height(const text_engine_state &state, font_face face,
                          float size);

void drain_glyphs(text_engine_state &state, std::uint64_t budget_microseconds);
void queue_prebake(text_engine_state &state);
void rebuild_atlas(text_engine_state &state);
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_H
