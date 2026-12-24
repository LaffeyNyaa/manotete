#ifndef MANOTETE_GAME_NET_SERVER_INTERNAL_H
#define MANOTETE_GAME_NET_SERVER_INTERNAL_H

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/net/server.h"

namespace manotete::game::data {
class store;
struct script_document;
} // namespace manotete::game::data

/// Message handlers and helpers shared by the server's translation units. The
/// room keeps one source file per message group, so the group entry points stay
/// declared here even though only the server calls them.
namespace manotete::game::net::server_detail {
/// The wire message for one catalog row: its table entry and the resource it
/// names, whose absence or unreadiness simply reports as unavailable.
message_catalog_entry catalog_message(const server_catalog_entry &entry,
                                      const server_resource *resource);

/// The name a presence is listed under: the character it plays, or its own
/// nickname before it picked one.
std::string presence_name(const message_player &info);

std::uint8_t online_flag(bool enabled, bool online);

/// Whether a snapshot archive rel is one flat ZIP directly under
/// `room-scripts/snapshots/`; the only place a script upload may live.
bool script_snapshot_rel_valid(std::string_view rel);

/// Every catalogued file one script document needs from the store it was read
/// from: its document, the bound map's scene images and music, the sprites its
/// actors stand in and the recorded voices its lines carry, with absolute
/// paths in that store.
std::vector<script_publish_file>
script_asset_files(const data::store &store,
                   const data::script_document &script);
} // namespace manotete::game::net::server_detail

namespace manotete::game::net {
using server_detail::catalog_message;
using server_detail::online_flag;
using server_detail::presence_name;
using server_detail::script_asset_files;
using server_detail::script_snapshot_rel_valid;

/// Whether the room may take one more member. Every path into the room,
/// including a computer player's, consults this one rule.
join_admission admit_member(bool already_joined, std::uint32_t members,
                            std::uint32_t capacity);

/// Everyone the room counts against its capacity: peers that entered plus the
/// computer players, which hold a slot each like a peer does.
std::uint32_t member_slots(const std::vector<server_peer> &peers,
                           const std::vector<server_bot> &bots);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_INTERNAL_H
