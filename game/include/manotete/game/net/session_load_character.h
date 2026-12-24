#ifndef MANOTETE_GAME_NET_SESSION_LOAD_CHARACTER_H
#define MANOTETE_GAME_NET_SESSION_LOAD_CHARACTER_H

#include <memory>

#include "manotete/game/net/character_json.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Loads a player's character.json into the wire identity, resolves its
/// expression and voice paths, and prefetches its textures.
class session_load_character {
  public:
    explicit session_load_character(session &session_ref);
    ~session_load_character();

    session_load_character(const session_load_character &) = delete;
    session_load_character &operator=(const session_load_character &) = delete;
    session_load_character(session_load_character &&) = delete;
    session_load_character &operator=(session_load_character &&) = delete;

    void preload_character(session_player &player);

    void apply_character_json(session_player &player,
                              const character_json &parsed);

    void apply_parsed_presets(const session_player &player,
                              const character_json &parsed,
                              session_character &character_data);

    void apply_parsed_expressions(const session_player &player,
                                  const character_json &parsed,
                                  session_character &character_data) const;

    /// @param player Player whose character document is loaded.
    /// @return True when the character is loaded and ready.
    /// @throws std::bad_alloc on parsing or container growth.
    [[nodiscard]] bool character_load(session_player &player);

    void resolve_character(session_player &player);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_LOAD_CHARACTER_H
