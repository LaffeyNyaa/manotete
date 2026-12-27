#ifndef MANOTETE_ENGINE_UI_FONT_BAKE_STORE_H
#define MANOTETE_ENGINE_UI_FONT_BAKE_STORE_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_set.h"

namespace manotete::engine::ui {
/// The disk side of the startup bake cache: the file naming and reading, the
/// pruning of stale fingerprints, and the one background save. It exists so a
/// launched game reuses an earlier bake instead of paying FreeType again while
/// never letting the cache folder grow a file per version forever.
class font_bake_store {
  public:
    /// One prune pass: the cache directory to clean and the file the save just
    /// wrote, which must survive it. Bundled so the two can never be swapped.
    struct prune_request {
        std::string directory;
        std::string keep;
    };

    /// @param fingerprint The value naming this bake's cache file.
    /// @return The file name of that fingerprint's cache.
    /// @throws std::bad_alloc when the string grows.
    static std::string file_name(std::uint64_t fingerprint);

    /// @param path A cache file's path, relative or absolute.
    /// @return The name without its directory part, so it matches a listing
    /// entry on either separator.
    static std::string_view file_tail(std::string_view path);

    /// Reads this fingerprint's cache file, discarding a file that cannot serve
    /// the bake, so the completed bake rewrites it cleanly instead of a
    /// half-written one being retried on every launch.
    /// @param path The cache file to read, or empty when no user data
    /// directory exists.
    /// @param fingerprint The value the file's header must carry.
    /// @return The stored glyphs, or nullopt when the file is absent, too
    /// large, unreadable or not this fingerprint's.
    /// @throws std::bad_alloc when a container or string grows.
    static std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
    read_entries(const std::string &path, std::uint64_t fingerprint);

    /// Keeps this fingerprint's file plus the most recently touched few, so an
    /// update loop does not leave a stale file for every version forever.
    /// @param request The directory to clean and the file this session's save
    /// just wrote, which is never removed.
    /// @throws std::bad_alloc when a container or string grows.
    static void prune(const prune_request &request);

    /// Saves the completed startup bake on one worker: a startup bake file is
    /// tens of megabytes raw, far too much to put on the frame the menu begins
    /// to fade in on.
    /// @param cache The cache to serialize; its entries move into the job, so
    /// it is left without them.
    /// @throws std::bad_alloc when a container or string grows.
    static void store(font_bake_cache &cache);

    /// Builds the cache a fresh session starts from: this fingerprint's file
    /// name, its entries when the file is usable and the directory it lives in.
    /// @param fonts The font set the bake fingerprint is computed from.
    /// @return The cache, empty but usable when no user data directory exists.
    /// @throws std::bad_alloc when a container or string grows.
    static font_bake_cache make_cache(const font_set &fonts);

  private:
    /// The four values one bake save carries; heap-allocated so the worker's
    /// task copy of the job can never throw.
    struct bake_save_job {
        std::unordered_map<std::uint64_t, baked_glyph> entries;
        std::string path;
        std::string directory;
        std::uint64_t fingerprint = 0;
    };

    /// @param job What one save writes: the entries, the file they belong in,
    /// its directory and the fingerprint the header carries.
    static void run_bake_save(const bake_save_job &job) noexcept;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_BAKE_STORE_H
