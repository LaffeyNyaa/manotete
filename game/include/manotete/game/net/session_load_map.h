#ifndef MANOTETE_GAME_NET_SESSION_LOAD_MAP_H
#define MANOTETE_GAME_NET_SESSION_LOAD_MAP_H

#include <memory>

#include <nlohmann/json.hpp>

#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
using json = nlohmann::ordered_json;
class session;

/// Parses the room's map document and prefetches its scene images on the
/// session's behalf.
class session_load_map {
  public:
    explicit session_load_map(session &session_ref);
    ~session_load_map();

    session_load_map(const session_load_map &) = delete;
    session_load_map &operator=(const session_load_map &) = delete;
    session_load_map(session_load_map &&) = delete;
    session_load_map &operator=(session_load_map &&) = delete;

    void preload_map();
    void load_map_scene(const json &item);
    void load_map_scenes(const json &root);
    void load_map_music(const json &item);
    void load_map_musics(const json &root);

    /// Re-resolves music paths whose resource was unpublished when the map
    /// first loaded.
    void resolve_pending_music_paths();

    /// @return True when the map document parsed and carries at least one
    /// scene.
    /// @throws std::bad_alloc on parsing or container growth.
    [[nodiscard]] bool map_load();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_LOAD_MAP_H
