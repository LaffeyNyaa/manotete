#ifndef MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_H
#define MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_H

// Persisted results of the startup font bake, so a launch whose fonts and bake
// parameters match an earlier one packs the atlas from disk instead of paying
// FreeType again.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/bytes.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer.h"

namespace manotete::engine::ui {
/// The whole life of one session's disk-backed glyph bake: which glyphs the
/// startup set needs, which are already known with their texels, and the one
/// background writer that saves what was newly baked when the set completes.
/// A POD state struct reached by free functions, like the text engine's other
/// internal state, because several sources of the engine feed it.
struct font_bake_cache {
    /// Baked glyphs keyed like the atlas cache, texels included: applied from
    /// disk at startup and filled in by every fresh bake until the save.
    std::unordered_map<std::uint64_t, baked_glyph> entries;

    /// Keys the startup prebake asked for; only these are kept, so glyphs a
    /// player types later never grow the file.
    std::unordered_set<std::uint64_t> wanted;

    std::string directory;
    std::string path;
    std::uint64_t fingerprint = 0;

    /// A complete file for this fingerprint parsed at startup.
    bool disk_hit = false;

    /// The startup set was served entirely from disk, so the loading screen
    /// can be skipped once the shader cache hits too.
    bool ready = false;

    /// Something was baked fresh this session and belongs in the file.
    bool dirty = false;

    /// The set completed; the cache is saved (or dropped) and frozen.
    bool finalized = false;

    core::background_task_set saver;
};

/// Everything that changes baked glyph output folded into one value: the font
/// file contents, the game version, the FreeType version and the bake
/// parameters. A mismatch names a different cache file, so an update retires
/// the old entries instead of reading stale ones.
std::uint64_t font_bake_fingerprint(const font_set &fonts,
                                    std::string_view game_version);

/// The whole cache file for one fingerprint: a header and a compressed glyph
/// stream, byte-deterministic for the same entries.
/// @throws std::bad_alloc when a container or string grows.
std::vector<std::uint8_t>
font_bake_encode(std::uint64_t fingerprint,
                 const std::unordered_map<std::uint64_t, baked_glyph> &entries);

/// The entries a file holds, or nothing when the bytes are corrupt, truncated,
/// not this fingerprint's, or claim more than a real bake could produce; a
/// rejected file makes the caller bake normally instead of failing.
/// @throws std::bad_alloc when a container or string grows.
std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
font_bake_decode(std::uint64_t fingerprint, core::const_byte_span bytes);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_H
