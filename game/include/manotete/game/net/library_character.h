#ifndef MANOTETE_GAME_NET_LIBRARY_CHARACTER_H
#define MANOTETE_GAME_NET_LIBRARY_CHARACTER_H

#include <string>
#include <string_view>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::data {
struct character;
}

namespace manotete::game::net {
/** The host library's character with the given id, or nullptr when the local
    data directory has none. */
const data::character *library_character(const core::state &game,
                                         std::string_view id);

/** The local file backing a character's first sprite, or empty when it has no
    expression. */
std::string character_preview(const core::state &game,
                              const data::character &character_data);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_LIBRARY_CHARACTER_H
