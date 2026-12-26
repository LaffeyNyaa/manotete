#ifndef MANOTETE_GAME_UI_ROLE_GRID_CACHE_H
#define MANOTETE_GAME_UI_ROLE_GRID_CACHE_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/screen_types.h"

namespace manotete::game::net {
struct playable_role;
class session;
} // namespace manotete::game::net

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The catalog behind the role grid changes only when a room event rewrites it,
/// so the frame re-verifies a cached copy instead of rebuilding it, and the
/// card descriptors live in storage the grid reuses.
class role_grid_cache {
  public:
    static role_grid_cache &instance();

    /// The catalog the grid should draw: the session's own copy on a host
    /// client, otherwise a cached rebuild.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed role list that stays valid until the next refresh.
    /// @throws std::bad_alloc when the role list is rebuilt.
    const std::vector<net::playable_role> &synced_roles(core::game &game);

    /// Rebuilds the card descriptors from `roles`.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param roles Borrowed role list the cards describe.
    /// @return Borrowed vector of card descriptors rebuilt for the catalog.
    /// @throws std::bad_alloc when the card list or its previews grow.
    std::vector<card_view> &
    refresh_cards(core::game &game,
                  const std::vector<net::playable_role> &roles);

  private:
    /// The texture of a role preview, empty until it is uploaded.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param role Role whose colour and permissions are resolved.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static image role_image(core::game &game, const net::playable_role &role);

    /// A host client keeps the authoritative catalog on the session, where the
    /// UI can read it without the by-value rebuild.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed result, or nullptr when none is available.
    static const std::vector<net::playable_role> *
    catalog_source(core::game &game);

    const net::session *session = nullptr;
    std::uint32_t owner = 0;
    std::size_t characters = 0;
    std::size_t revision = 0;
    std::vector<net::playable_role> cached_roles;
    std::vector<card_view> cards;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ROLE_GRID_CACHE_H
