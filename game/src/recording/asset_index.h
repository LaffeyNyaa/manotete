#ifndef MANOTETE_GAME_RECORDING_ASSET_INDEX_H
#define MANOTETE_GAME_RECORDING_ASSET_INDEX_H

#include <string>
#include <unordered_map>

namespace manotete::game::net {
class session;
}

namespace manotete::game::recording::recorder_detail {
/// Where the session keeps each asset it holds: recording a scene, a character
/// or a map asks it for the room-relative name to store a runtime path under.
class asset_index {
  public:
    /// @param session Session whose resources and owned files are indexed.
    /// @throws std::bad_alloc when the index allocates.
    explicit asset_index(const net::session &session);

    /// @param path Absolute path the session reports for an asset.
    /// @return Room-relative name of that asset, or null when the session does
    /// not hold it.
    [[nodiscard]] const std::string *find(const std::string &path) const;

  private:
    std::unordered_map<std::string, std::string> rel_by_path_;
};
} // namespace manotete::game::recording::recorder_detail

#endif // MANOTETE_GAME_RECORDING_ASSET_INDEX_H
