#ifndef MANOTETE_GAME_NET_PROTOCOL_ROOM_H
#define MANOTETE_GAME_NET_PROTOCOL_ROOM_H

#include <array>
#include <cstdint>
#include <string_view>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/// The wire and the old journals keep this int32 in a `scene` field for a
/// member that stands in no scene; in memory the same fact is an empty
/// optional.
inline constexpr std::int32_t no_scene_wire = -1;

/// Wire structs keep fixed arrays and explicit padding so their byte layout
/// stays stable across the network. `resource_owner` is the peer whose machine
/// provides this player's character resources; it is not always the player's
/// own peer id. `virtual_role` marks a room-owned presence no player plays.
/// `observer` marks a peer that watches without playing a character and is
/// invisible to everyone else. `joined` marks a player who entered the room
/// through the join screen, so a peer still browsing the role cards is not
/// counted as a member.
struct message_player {
    std::uint32_t id = 0;
    std::uint32_t resource_owner = 0;
    std::uint32_t stand = 0;
    std::uint32_t expression = 0;
    std::int32_t scene = 0;
    std::uint16_t ping = 0;
    std::uint8_t in_game = 0;
    std::uint8_t joined = 0;
    std::uint8_t synced = 0;
    std::array<char, name_capacity> nickname{};
    std::array<char, id_capacity> character_id{};
    std::array<char, name_capacity> character_name{};
    std::array<std::uint8_t, 3> color{};
    std::uint8_t virtual_role = 0;
    std::uint8_t observer = 0;
    std::uint8_t bot = 0;
    std::array<std::uint8_t, 1> padding{};
};

static_assert(sizeof(message_player) == 224);

/// A connecting client carries no character; roles are claimed later. The
/// game version travels with the protocol number so a build can reject a peer
/// whose protocol happens to match but whose build does not.
struct message_hello {
    std::uint32_t version = 0;
    std::array<char, name_capacity> nickname{};
    std::array<char, game_version_capacity> game_version{};
    std::array<char, id_capacity> player_uuid{};
    std::array<std::uint8_t, 4> padding{};
};

static_assert(sizeof(message_hello) == 168);

/// Compares the whole game version of a hello with the local build; a field
/// clipped on the wire can never pass as the longer version it came from.
bool game_version_matches(const message_hello &hello,
                          std::string_view expected);

/// The role a client claims, sent with `msg::Enter`.
struct message_claim {
    std::array<char, id_capacity> character_id{};
    std::array<char, name_capacity> character_name{};
    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, 1> padding{};
};

static_assert(sizeof(message_claim) == 132);

/// `host_characters` tells the client the room supplies its own role list.
/// `voice_online` reports the speech stage and `mt_online` the translation
/// stage; each is set only where that stage is enabled and served online.
/// `bots_enabled` reports that the room was created with computer players
/// allowed, so an admin may open their window and add them.
struct message_welcome {
    std::uint32_t player_id = 0;
    std::uint32_t capacity = 0;
    std::uint8_t voice_synthesis = 0;
    std::uint8_t voice_translation = 0;
    std::uint8_t has_thumbnail = 0;
    std::uint8_t host_characters = 0;
    std::array<std::uint8_t, hash_size> thumbnail{};
    std::array<char, name_capacity> room_name{};
    std::array<char, id_capacity> map_id{};
    std::array<char, name_capacity> map_name{};
    std::uint8_t voice_online = 0;
    std::uint8_t mt_online = 0;
    std::uint8_t bots_enabled = 0;
    std::array<std::uint8_t, 1> padding{};
};

static_assert(sizeof(message_welcome) == 240);

struct message_reject {
    std::array<char, reason_capacity> reason{};
};

static_assert(sizeof(message_reject) == 128);

/// `voice_online` reports the speech stage and `mt_online` the translation
/// stage of the room; `voice_fish` reports that an online speech stage is
/// served by Fish, whose characters may synthesize from a reference id instead
/// of an imported sample; `voice_tone` reports that the served speech model
/// accepts a delivery prompt.
struct message_room_state {
    std::array<char, name_capacity> room_name{};
    std::array<char, id_capacity> map_id{};
    std::array<char, name_capacity> map_name{};
    std::uint32_t capacity = 0;
    std::uint32_t count = 0;
    std::uint8_t voice_synthesis = 0;
    std::uint8_t voice_translation = 0;
    std::array<std::uint8_t, 2> padding{};
    std::array<message_player, max_players> players{};
    std::uint8_t voice_online = 0;
    std::uint8_t mt_online = 0;
    std::uint8_t voice_fish = 0;
    std::uint8_t voice_tone = 0;
    std::uint32_t global_music_index = 0;
};

static_assert(sizeof(message_room_state) == 7380);

struct message_enter_accepted {
    std::int32_t scene = 0;
    std::uint32_t player_id = 0;
};

static_assert(sizeof(message_enter_accepted) == 8);

/// The explicit reason one client still waits for entry, plus the player whose
/// progress blocks it and how many resources that player still misses.
struct message_wait_status {
    std::uint32_t reason = 0;
    std::uint32_t player = 0;
    std::uint32_t missing = 0;
    std::array<std::uint8_t, 4> padding{};
};

static_assert(sizeof(message_wait_status) == 16);

/// Authoritative global playlist ordinal published by the host. The reserved
/// word keeps the message fixed length for future flags.
struct message_global_music {
    std::uint32_t index = 0;
    std::uint32_t reserved = 0;
};

static_assert(sizeof(message_global_music) == 8);

struct message_move {
    std::int32_t scene = 0;
};

static_assert(sizeof(message_move) == 4);

/// An observer asks to be moved to the scene of one room presence.
struct message_teleport {
    std::uint32_t target = 0;
};

static_assert(sizeof(message_teleport) == 4);

struct message_stand {
    std::uint32_t target = 0;
};

static_assert(sizeof(message_stand) == 4);

struct message_expression {
    std::uint32_t index = 0;
};

static_assert(sizeof(message_expression) == 4);

struct message_admin_login {
    std::array<char, password_capacity> password{};
};

static_assert(sizeof(message_admin_login) == 64);

struct message_admin_result {
    std::uint8_t ok = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_admin_result) == 4);

struct message_kick {
    std::uint32_t target = 0;
};

static_assert(sizeof(message_kick) == 4);

/// A kick reports no reason to the client yet; `reason` stays on the wire as
/// reserved so the message layout needs no protocol bump.
struct message_kicked {
    std::uint8_t reason = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_kicked) == 4);

struct message_ping {
    std::uint32_t token = 0;
};

static_assert(sizeof(message_ping) == 4);

/// A join screen's lightweight probe of whether a room is up; it never makes
/// the sender a member and the room answers without a handshake.
struct message_query {
    std::uint32_t token = 0;
    std::uint32_t padding = 0;
};

static_assert(sizeof(message_query) == 8);

/// The answer to a query, carrying only what the join list draws; the token is
/// echoed so a probe can drop a reply that answers an older request.
struct message_query_reply {
    std::uint32_t token = 0;
    std::uint16_t protocol = 0;
    std::uint16_t padding = 0;
    std::uint32_t capacity = 0;
    std::uint32_t players = 0;
    std::array<char, name_capacity> room_name = {};
    std::array<char, game_version_capacity> game_version = {};
};

static_assert(sizeof(message_query_reply) == 112);

/// One playable role of the room. `preview` is the hash of the character's
/// first sprite, so a card can show it before the character is claimed.
struct message_role_entry {
    std::array<char, id_capacity> character_id{};
    std::array<char, name_capacity> character_name{};
    std::array<std::uint8_t, 3> color{};
    std::uint8_t unique = 0;
    std::uint8_t taken = 0;
    std::uint8_t has_preview = 0;
    std::array<std::uint8_t, 1> padding{};
    std::array<std::uint8_t, hash_size> preview{};
};

static_assert(sizeof(message_role_entry) == 167);

struct message_roles {
    std::uint32_t count = 0;
    std::uint32_t padding = 0;
    std::array<message_role_entry, max_roles> roles{};
};

static_assert(sizeof(message_roles) == 5352);

/// A claim the room refused, so the player has to choose another role.
struct message_role_denied {
    std::array<char, id_capacity> character_id{};
};

static_assert(sizeof(message_role_denied) == 64);

/// Why the room went away, sent before the host drops every connection so a
/// client can name the reason instead of only reporting a lost connection.
/// `reason` holds a localization key, the way `message_reject` does.
struct message_room_closed {
    std::array<char, reason_capacity> reason{};
};

static_assert(sizeof(message_room_closed) == 128);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_ROOM_H
