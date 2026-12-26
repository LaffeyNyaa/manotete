#ifndef MANOTETE_GAME_RECORDING_ASSET_COPY_BUILDER_H
#define MANOTETE_GAME_RECORDING_ASSET_COPY_BUILDER_H

#include <string>
#include <unordered_set>
#include <vector>

#include "manotete/game/recording/recorder_assets.h"

namespace manotete::game::recording::recorder_detail {
class asset_index;

/// Collects the files one recording has to copy, so a definition never lists a
/// file twice and every failure it cannot prevent is reported where it happens.
class asset_copy_builder {
  public:
    /// @param path Runtime path the session reports for an asset.
    /// @return Trailing name after the last separator, or the whole path when
    /// it holds none.
    static std::string file_name_of(const std::string &path);

    /// Appends the copy of `source` under `rel` unless that name is already
    /// queued or either side is empty.
    /// @throws std::bad_alloc when the copy list or the name set grows.
    static void add_copy(std::vector<asset_copy> &copies,
                         std::unordered_set<std::string> &stored,
                         const std::string &source, const std::string &rel);

    /// Appends the copy of one map asset, falling back to the map's own folder
    /// when the session does not know the source under a stored name.
    /// @return Room-relative name the definition records, empty when the asset
    /// cannot be placed.
    /// @throws std::bad_alloc when the copy list or the name set grows.
    static std::string add_map_asset(const asset_index &index,
                                     const std::string &map_id,
                                     const std::string &source,
                                     std::vector<asset_copy> &copies,
                                     std::unordered_set<std::string> &stored);

    /// @param directory Directory the copies of one asset need.
    static void make_directories(const std::string &directory);

    /// Reports a copy that failed after it was queued.
    /// @param rel Room-relative name the asset was stored under.
    static void warn_copy_failed(const std::string &rel);

  private:
    /// @param index Assets the session holds.
    /// @param path Absolute path the session reports for an asset.
    /// @return Room-relative name the session stores that path under, empty
    /// when it holds none.
    static std::string stored_rel(const asset_index &index,
                                  const std::string &path);
};
} // namespace manotete::game::recording::recorder_detail

#endif // MANOTETE_GAME_RECORDING_ASSET_COPY_BUILDER_H
