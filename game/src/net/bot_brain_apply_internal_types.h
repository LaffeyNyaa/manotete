#ifndef MANOTETE_GAME_NET_BOT_BRAIN_APPLY_INTERNAL_TYPES_H
#define MANOTETE_GAME_NET_BOT_BRAIN_APPLY_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::net {
/// One string member read out of a tool call's JSON arguments; bundled so a
/// swapped pair cannot compile.
struct argument_member {
    std::string_view arguments;
    std::string_view key;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOT_BRAIN_APPLY_INTERNAL_TYPES_H
