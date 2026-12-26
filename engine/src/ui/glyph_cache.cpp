#include "manotete/engine/ui/glyph_cache.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "manotete/engine/ui/font_bake_store.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_atlas.h"

namespace manotete::engine::ui::text_detail {
namespace {
/// The glyph cache converges on what the screens actually print; the budget
/// is set so the survivors of a rebuild still repack comfortably inside the
/// atlas even when every glyph bakes at its largest rendered side.
constexpr std::size_t glyph_cache_limit = 1536;
} // namespace

void glyph_cache::stamp_glyph(text_engine_state &state, std::uint64_t key) {
    state.glyph_used[key] = ++state.glyph_clock;
}

void glyph_cache::prune_glyphs(text_engine_state &state) {
    if (!state.bake_cache.finalized ||
        state.glyphs.size() <= glyph_cache_limit) {
        return;
    }

    const std::size_t excess = state.glyphs.size() - glyph_cache_limit;

    std::vector<std::uint64_t> stamps;

    stamps.reserve(state.glyph_used.size());

    for (const auto &entry : state.glyph_used) {
        stamps.push_back(entry.second);
    }

    const std::ptrdiff_t cut = static_cast<std::ptrdiff_t>(excess) - 1;

    std::nth_element(stamps.begin(), stamps.begin() + cut, stamps.end());

    const std::uint64_t threshold = stamps.at(excess - 1);

    std::vector<std::uint64_t> evicted;

    for (const auto &entry : state.glyph_used) {
        if (entry.second <= threshold) {
            state.glyphs.erase(entry.first);
            evicted.push_back(entry.first);
        }
    }

    for (const std::uint64_t key : evicted) {
        state.glyph_used.erase(key);
    }
}

text_glyph &glyph_cache::finish_glyph(text_engine_state &state,
                                      std::uint64_t key,
                                      const text_glyph &glyph,
                                      text_glyph *placeholder) {
    if (placeholder != nullptr) {
        *placeholder = glyph;
        return *placeholder;
    }

    const auto stored = state.glyphs.try_emplace(key, glyph).first;

    glyph_cache::prune_glyphs(state);

    return stored->second;
}

std::vector<std::uint64_t>
glyph_cache::hottest_glyphs(const text_engine_state &state) {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> used;

    used.reserve(state.glyph_used.size());

    for (const auto &entry : state.glyph_used) {
        const auto glyph = state.glyphs.find(entry.first);

        if (glyph != state.glyphs.end() && glyph->second.visible) {
            used.emplace_back(entry.first, entry.second);
        }
    }

    const std::size_t keep = used.size() - (used.size() / 2U);

    std::partial_sort(used.begin(),
                      used.begin() + static_cast<std::ptrdiff_t>(keep),
                      used.end(),
                      [](const std::pair<std::uint64_t, std::uint64_t> &left,
                         const std::pair<std::uint64_t, std::uint64_t> &right) {
                          return left.second > right.second;
                      });

    std::vector<std::uint64_t> keys;

    keys.reserve(keep);

    for (std::size_t entry = 0; entry < keep; ++entry) {
        keys.push_back(used.at(entry).first);
    }

    return keys;
}

void glyph_cache::settle_bake_cache(text_engine_state &state) {
    font_bake_cache &cache = state.bake_cache;

    if (cache.finalized || state.prebake_done < state.prebake_total) {
        return;
    }

    cache.finalized = true;

    if (cache.dirty) {
        detail::font_bake_store::store(cache);
    }

    cache.entries = {};
    cache.wanted = {};
}

text_glyph &glyph_cache::store_baked_glyph(text_engine_state &state,
                                           const baked_glyph &baked,
                                           baked_glyph *steal) {
    const std::uint64_t key = glyph_key(baked.face, baked.codepoint);
    auto &glyphs = state.glyphs;
    const auto cached = glyphs.find(key);

    glyph_cache::stamp_glyph(state, key);

    // Every bake of a startup-set glyph keeps its texels, including one an
    // earlier dedup already packed: the save wants the whole set even when
    // the atlas deduplicates the work. It runs once the last read of the
    // bake is done, so the texels can move straight into the save.
    const auto keep_texels = [&state, &baked, key, steal] {
        font_bake_cache &cache = state.bake_cache;

        if (cache.finalized || !cache.wanted.contains(key)) {
            return;
        }

        const bool inserted =
            steal != nullptr
                ? cache.entries.try_emplace(key, std::move(*steal)).second
                : cache.entries.try_emplace(key, baked).second;

        if (inserted) {
            cache.dirty = true;
        }
    };

    text_glyph *placeholder = nullptr;

    if (cached != glyphs.end()) {
        if (cached->second.visible || !baked.visible) {
            keep_texels();
            return cached->second;
        }

        placeholder = &cached->second;
    }

    text_glyph glyph;

    glyph.advance = baked.advance;

    if (!baked.visible) {
        keep_texels();
        return glyph_cache::finish_glyph(state, key, glyph, placeholder);
    }

    atlas_slot slot;

    const texel_extent extent{
        .width = baked.texel_width,
        .height = baked.texel_height,
    };

    if (!state.atlas.reserve(extent, slot)) {
        // Only a glyph that could fit a fresh page is worth retrying; one
        // that is larger than a page would fail the same way on every
        // rebuild, and must not clear a rebuild another glyph already asked
        // for.
        state.atlas_full = state.atlas_full || text_atlas::holds(extent);
        keep_texels();
        return glyph_cache::finish_glyph(state, key, glyph, placeholder);
    }

    state.atlas.upload(slot, extent,
                       std::span<const std::uint8_t>{baked.texels});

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

    keep_texels();
    return glyph_cache::finish_glyph(state, key, glyph, placeholder);
}
} // namespace manotete::engine::ui::text_detail
