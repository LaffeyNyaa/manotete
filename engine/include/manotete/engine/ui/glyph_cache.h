#ifndef MANOTETE_ENGINE_UI_GLYPH_CACHE_H
#define MANOTETE_ENGINE_UI_GLYPH_CACHE_H

#include <cstdint>
#include <vector>

#include "manotete/engine/ui/text_engine_state.h"

namespace manotete::engine::ui::text_detail {
/// The lifetime rules of the text engine's glyph cache: which use stamp each
/// entry carries, when the cache is trimmed to its budget, and how a finished
/// bake reaches it. It exists so the cache can track the working set instead of
/// every code point the game ever printed.
class glyph_cache {
  public:
    /// Records this use of one glyph; the stamps are unique ticks, so the
    /// coldest entries of the cache can be picked without a full sort.
    /// @param state The text engine holding the cache.
    /// @param key The glyph's cache key.
    /// @throws std::bad_alloc when a container or string grows.
    static void stamp_glyph(text_engine_state &state, std::uint64_t key);

    /// Once the startup set has settled, the cache may not outgrow its budget:
    /// an evicted glyph re-bakes on demand like any cold one.
    /// @param state The text engine holding the cache.
    /// @throws std::bad_alloc when a container or string grows.
    static void prune_glyphs(text_engine_state &state);

    /// Stores one finished glyph: a placeholder already in the table is
    /// overwritten in place, every other glyph is inserted and the cache pruned
    /// to its budget.
    /// @param state The text engine holding the cache.
    /// @param key The glyph's cache key.
    /// @param glyph The glyph to store.
    /// @param placeholder The table entry to overwrite in place, or null when
    /// the glyph is not held as a placeholder.
    /// @return The glyph now held by the cache.
    /// @throws std::bad_alloc when a container or string grows.
    static text_glyph &finish_glyph(text_engine_state &state, std::uint64_t key,
                                    const text_glyph &glyph,
                                    text_glyph *placeholder);

    /// The keys of the newest half of the cache; `rebuild_atlas` re-queues
    /// these instead of the whole startup table, which is what keeps one
    /// rebuild from racing the atlas straight back into another full reset.
    /// @param state The text engine holding the cache.
    /// @return The keys to re-queue, hottest first.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<std::uint64_t>
    hottest_glyphs(const text_engine_state &state);

    /// Ends the cache's life with the startup set: once every queued glyph has
    /// reached the atlas the file is written from the worker thread and the
    /// texel copy held for the save goes away.
    /// @param state The text engine holding the cache.
    /// @throws std::bad_alloc when the save's job cannot be allocated.
    static void settle_bake_cache(text_engine_state &state);

    /// The shared body of both store_glyph overloads: `steal` names the glyph
    /// the startup save may take its texels from by move, or null to copy them
    /// out of `baked`, which still belongs to the caller.
    /// @param state The text engine holding the cache.
    /// @param baked The fresh bake to store.
    /// @param steal The bake whose texels the save may move, or null.
    /// @return The glyph now held by the cache.
    /// @throws std::bad_alloc when a container or string grows.
    static text_glyph &store_baked_glyph(text_engine_state &state,
                                         const baked_glyph &baked,
                                         baked_glyph *steal);
};
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_GLYPH_CACHE_H
