#ifndef MANOTETE_GAME_NET_SESSION_LOAD_H
#define MANOTETE_GAME_NET_SESSION_LOAD_H

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
using json = nlohmann::ordered_json;
class session;

/// Internal component of a live session, implemented in one translation unit.
class session_load {
  public:
    explicit session_load(session &owner);
    ~session_load();
    session_load(const session_load &) = delete;
    session_load &operator=(const session_load &) = delete;
    session_load(session_load &&) = delete;
    session_load &operator=(session_load &&) = delete;

    void preload_map();
    void preload_character(session_player &player);

    [[nodiscard]] owned_resource *
    owned_add(engine::core::const_byte_span hash, std::string_view rel,
              std::string_view path, resource_kind kind, std::uint32_t owner);

    [[nodiscard]] const owned_resource *
    owned_find_hash(engine::core::const_byte_span hash) const;

    [[nodiscard]] const owned_resource *
    owned_find_rel(std::string_view rel) const;

    void release_character(session_player &player);
    void load_map_scene(const json &item);
    void load_map_scenes(const json &root);
    void load_map_music(const json &item);
    void load_map_musics(const json &root);
    void resolve_pending_music_paths();
    [[nodiscard]] bool map_load();

    void apply_character_json(session_player &player,
                              const character_json &parsed);

    void apply_parsed_presets(const session_player &player,
                              const character_json &parsed,
                              session_character &character_data);

    void apply_parsed_expressions(const session_player &player,
                                  const character_json &parsed,
                                  session_character &character_data) const;

    [[nodiscard]] bool character_load(session_player &player);
    void resolve_character(session_player &player);
    void refresh_runtime();
    void run_load_task();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_LOAD_H
