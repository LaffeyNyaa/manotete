#ifndef MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H
#define MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H

#include <cstdint>
#include <string_view>

namespace manotete::game::net::detail {
/// One presence an item action may name as its receiver, paired with the id
/// that presence resolves to so a name can never travel without its owner.
struct bot_item_target {
    std::string_view name;
    std::uint32_t id = 0;
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H
