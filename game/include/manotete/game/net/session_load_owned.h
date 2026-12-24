#ifndef MANOTETE_GAME_NET_SESSION_LOAD_OWNED_H
#define MANOTETE_GAME_NET_SESSION_LOAD_OWNED_H

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Owns the digest and relative-path indexes for a session's published files,
/// and drops a player's loaded character assets when its identity changes.
class session_load_owned {
  public:
    explicit session_load_owned(session &owner);
    ~session_load_owned();

    session_load_owned(const session_load_owned &) = delete;
    session_load_owned &operator=(const session_load_owned &) = delete;
    session_load_owned(session_load_owned &&) = delete;
    session_load_owned &operator=(session_load_owned &&) = delete;

    /// @param hash Digest of the resource contents.
    /// @param rel Relative path the resource is catalogued under.
    /// @param path Local file path serving the resource.
    /// @param kind Resource category recorded for the owner.
    /// @param owner Index of the player owning the resource.
    /// @return The inserted or refreshed owned row.
    /// @throws std::bad_alloc on index or vector growth.
    [[nodiscard]] owned_resource *
    owned_add(engine::core::const_byte_span hash, std::string_view rel,
              std::string_view path, resource_kind kind, std::uint32_t owner);

    /// @param hash Digest to look up.
    /// @return The matching owned row, or nullptr when absent.
    /// @throws std::bad_alloc when the digest index is repaired.
    [[nodiscard]] const owned_resource *
    owned_find_hash(engine::core::const_byte_span hash) const;

    /// @param rel Relative path to look up.
    /// @return The matching owned row, or nullptr when absent.
    /// @throws std::bad_alloc when the relative-path index is repaired.
    [[nodiscard]] const owned_resource *
    owned_find_rel(std::string_view rel) const;

    /// @param player Player whose character textures are released.
    void release_character(session_player &player);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_LOAD_OWNED_H
