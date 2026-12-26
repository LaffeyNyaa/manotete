#ifndef MANOTETE_GAME_NET_BOT_CHARACTER_PARSER_H
#define MANOTETE_GAME_NET_BOT_CHARACTER_PARSER_H

#include <string_view>

#include "manotete/game/net/server_bots.h"

namespace manotete::game::net::detail {
/// Turns a published `character.json` into the data one bot needs before it may
/// enter the room: the playable character with its sprites and preset lines,
/// plus the persona and the sprite rels the room checks for availability. A
/// legacy non-humanoid flag and the preset ceiling are applied the same way the
/// character editor and a client's own load apply them, so a bot never offers a
/// line its room could not have sent by hand.
class bot_character_parser {
  public:
    /// Fills `parsed` from `text`, leaving every field the document omits at
    /// its default.
    /// @param parsed Mutable parse target the caller then stores or discards.
    /// @param text Borrowed UTF-8 document text; must outlive the call.
    /// @return Whether `text` was a character document at all.
    /// @throws std::bad_alloc when building the parsed data allocates.
    [[nodiscard]] static bool parse(bot_character_data &parsed,
                                    std::string_view text);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_CHARACTER_PARSER_H
