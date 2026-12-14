#ifndef MANOTETE_GAME_NET_PROTOCOL_BOT_H
#define MANOTETE_GAME_NET_PROTOCOL_BOT_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/** What one computer player is doing. A bot the room still waits for
    character resources holds `WaitingSync`; `Joined` marks a bot playing in
    the map, and `Thinking` marks an online model call in flight; `Removed`
    tells the admin window to drop its row. */
enum class bot_status : std::uint8_t {
    WaitingSync = 0,
    Joined,
    Thinking,
    Removed,
};

/** What one line of a computer player's conversation is. The lines mirror the
    entries the room's brain sends to the online model, so an admin reads the
    same conversation the character experiences. */
enum class bot_entry_kind : std::uint8_t {
    Situational = 0,
    Heard,
    Reply,
    ToolCall,
    ToolResult,
    Notice,
    Observed,
};

/** Why the room refused to add a computer player; the admin window maps each
    value to its own localized text. */
enum class bot_add_reason : std::uint8_t {
    None = 0,
    NotEnabled,
    NoConfig,
    Capacity,
    CharacterUnavailable,
    NotAdmin,
};

inline constexpr std::size_t bot_entry_capacity = 1024;

/** One computer player's live statistics; the admin window keeps one row per
    bot and updates it from these. `context_tokens` is the context occupancy
    the last model call reported and `cache_permille` the share of the prompt
    the provider served from its cache, in thousandths. */
struct message_bot_state {
    std::uint32_t player_id = 0;
    std::uint32_t context_tokens = 0;
    std::uint16_t cache_permille = 0;
    std::uint8_t status = 0;
    std::array<std::uint8_t, 1> padding{};
    std::array<char, name_capacity> character_name{};
};

static_assert(sizeof(message_bot_state) == 76);

/** One conversation line of a computer player, sent to admins as it happens
    or in answer to a history request. `ordinal` orders the lines of one bot's
    whole conversation, so older pages arrive below the newest ones. */
struct message_bot_entry {
    std::uint32_t player_id = 0;
    std::uint32_t ordinal = 0;
    std::uint8_t kind = 0;
    std::array<std::uint8_t, 3> padding{};
    std::array<char, name_capacity> speaker{};
    std::array<char, bot_entry_capacity> text{};
};

static_assert(sizeof(message_bot_entry) == 1100);

/** Asks the room for the current computer players, or, with a nonzero id, for
    `count` conversation lines older than `before_ordinal` of that one bot. */
struct message_bot_request {
    std::uint32_t player_id = 0;
    std::uint32_t before_ordinal = 0;
    std::uint16_t count = 0;
    std::uint16_t padding = 0;
};

static_assert(sizeof(message_bot_request) == 12);

/** The whole computer player list at once; an admin window rebuilds its rows
    from one snapshot instead of diffing singles. */
struct message_bot_list {
    std::uint32_t count = 0;
    std::uint32_t padding = 0;
    std::array<message_bot_state, max_players> bots{};
};

static_assert(sizeof(message_bot_list) == 2440);

/** Whether adding one computer player succeeded, and why not when it did not;
    sent only to the admin that asked for the addition. */
struct message_bot_result {
    std::uint8_t ok = 0;
    std::uint8_t reason = 0;
    std::array<std::uint8_t, 2> padding{};
};

static_assert(sizeof(message_bot_result) == 4);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_BOT_H
