#include "manotete/game/ui/role_grid_cache.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::detail {
namespace {
/// @param role Role whose colour and permissions are resolved.
engine::ui::color role_tint(const net::playable_role &role) {
    return {
        .r = role.color.at(0),
        .g = role.color.at(1),
        .b = role.color.at(2),
        .a = 255,
    };
}

/// The role POD carries no equality of its own and its header is outside this
/// task, so the cache's change test is spelled out here.
/// @param left Left edge in logical pixels.
/// @param right Right edge in logical pixels.
/// @return True when same role holds; false otherwise.
bool same_role(const net::playable_role &left,
               const net::playable_role &right) {
    return left.id == right.id && left.name == right.name &&
           left.color == right.color && left.preview == right.preview &&
           left.preview_hash == right.preview_hash &&
           left.local_index == right.local_index &&
           left.resource_owner == right.resource_owner &&
           left.has_local == right.has_local &&
           left.has_preview_hash == right.has_preview_hash &&
           left.unique == right.unique && left.taken == right.taken;
}

bool same_roles(const std::vector<net::playable_role> &left,
                const std::vector<net::playable_role> &right) {
    return left.size() == right.size() &&
           std::equal(left.begin(), left.end(), right.begin(), same_role);
}
} // namespace

role_grid_cache &role_grid_cache::instance() {
    static role_grid_cache cache;
    return cache;
}

const std::vector<net::playable_role> &
role_grid_cache::synced_roles(core::game &game) {
    if (const auto *catalog = catalog_source(game); catalog != nullptr) {
        if (!same_roles(*catalog, cached_roles)) {
            cached_roles = *catalog;
        }

        return cached_roles;
    }

    const net::session *current = game.session();

    const std::uint32_t self_owner =
        current != nullptr ? current->room().self_id : 0;

    const std::size_t count = game.data()->characters().size();

    if (current != session || self_owner != owner || count != characters ||
        game.packages().revision() != revision) {
        session = current;
        owner = self_owner;
        characters = count;
        revision = game.packages().revision();
        cached_roles = game.playable_roles();
    }

    return cached_roles;
}

std::vector<card_view> &
role_grid_cache::refresh_cards(core::game &game,
                               const std::vector<net::playable_role> &roles) {
    cards.clear();
    cards.reserve(roles.size());

    for (const net::playable_role &role : roles) {
        const image asset = role_image(game, role);

        card_view card;

        card.name = role.name;
        card.image = asset.texture;
        card.image_aspect = asset.aspect();
        card.fit = card_fit::Contain;
        card.name_tint = role_tint(role);
        card.disabled = role.taken;

        cards.push_back(card);
    }

    return cards;
}

image role_grid_cache::role_image(core::game &game,
                                  const net::playable_role &role) {
    image result;

    if (role.preview.empty()) {
        return result;
    }

    result.texture = game.assets()->texture(role.preview);

    if (result.texture == engine::gpu::texture_none) {
        return result;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(result.texture);
    result.width = size.first;
    result.height = size.second;

    return result;
}

const std::vector<net::playable_role> *
role_grid_cache::catalog_source(core::game &game) {
    if (game.session() != nullptr && game.session()->uses_host_roles()) {
        return &game.session()->context().role_catalog;
    }

    return nullptr;
}
} // namespace manotete::game::ui::detail
