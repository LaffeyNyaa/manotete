#ifndef MANOTETE_GAME_NET_SERVER_OPS_H
#define MANOTETE_GAME_NET_SERVER_OPS_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
/// Whether reserving one more whole file of `bytes` still fits the room's
/// buffer budget; the subtraction keeps a `used` near the type's maximum from
/// wrapping the sum into a false positive.
bool upload_budget_fits(std::size_t used, std::size_t bytes);

/// Records `now` and reports whether this state change may be applied: the
/// first always may, a repeat after a full interval may, and anything inside
/// the window is dropped.
bool state_change_due(std::uint64_t &last_ticks, std::uint64_t now);

/// Whether `sent` already records `hash` inside the need grace window, so the
/// client's repeat request does not start the same file a second time.
bool transfer_recent_match(const server_sent_transfer &sent,
                           engine::core::const_byte_span hash,
                           std::uint64_t now);

std::unique_ptr<server_state> create(session &session,
                                     const boot_digests &digests);

void client_connected(server_state &state, std::uint32_t peer);
void client_disconnected(server_state &state, std::uint32_t peer);

void receive(server_state &state, std::uint32_t peer, msg type,
             const void *data, std::size_t size);

void update(server_state &state);
void refresh_room(server_state &state);

/// Admits players to the room, which is what lets a guest stay connected; the
/// host calls it when it reaches the role cards, a served room when it finished
/// preparing, and repeating the call changes nothing.
void open_room(server_state &state);

/// Tells every peer why the room is going away before the host drops them, so
/// each client can name the reason instead of only reporting a lost
/// connection; `reason_key` is a localization key, and closing a closed room
/// changes nothing.
void close_room(server_state &state, std::string_view reason_key);

/// Puts the global music clock on the room's current track. The host owns that
/// clock because only its tracks are allowed to end, so the playlist advances
/// nowhere else.
void start_room_music(server_state &state);

/// Moves the global playlist on when the current track ended on the host.
void advance_room_music(server_state &state);

/// Drops the global music clock when the room stops playing.
void stop_room_music(server_state &state);

/// Puts the global playlist back on one track without moving past it, so the
/// room's own music returns after a playback interrupted it.
void resume_room_music(server_state &state, std::uint32_t index);

/// Reports one utterance's stage to the peers in the speaker's scene.
void broadcast_voice_status(server_state &state,
                            const assets::voice_status_event &event);

/// Sends EnterAccepted to every peer whose wait reason is None, and reports
/// the explicit reason to every peer that still waits. A client leaves the
/// loading screen as soon as its own reason is None.
void try_accept(server_state &state);

/// Whether some client has entered but has not been let into the room yet.
bool accept_pending(const server_state &state);

/// Reports a cooldown that applies to one peer's current scene.
void send_cooldown(server_state &state, const server_peer &peer);

/// Finds the peer with the given id, or nullptr when there is none.
server_peer *peer_find(server_state &state, std::uint32_t id);

/// A peer pending its disconnect grace still counts as a room member.
bool holds_slot(const server_peer &peer);

/// Returns the selected map from the local data directory.
const data::map *server_map(const server_state &state);

/// Builds the room snapshot both a serving room's own client and a broadcast
/// share, so every field and player is filled in exactly one place.
message_room_state room_snapshot(const session &session_data,
                                 const server_state &state);

/// Sends the current room state to every peer holding a slot. The first call
/// of an update frame ships on the spot; a later one in the same frame marks
/// the snapshot pending instead of broadcasting it twice, and the frame's end
/// flushes the pending snapshot once the interval has passed.
void broadcast_room(server_state &state);

/// Asks for the room's next snapshot without broadcasting now: the peer-command
/// handlers use it so a client flood reaches the room at the broadcast rate,
/// never once per accepted command.
void request_room_refresh(server_state &state);

/// Removes the peer at `index` and cleans up everything it owned.
void remove_peer(server_state &state, std::size_t index);

/// Writes one fully uploaded resource into the local cache and records its
/// digest; the caller then releases the accumulated buffer, so the cache and
/// the upload budget stay in step.
bool write_resource(server_state &state, server_resource &resource);

/// The scene a player is dropped into when it enters the map.
std::int32_t spawn_scene(const server_state &state);

/// Builds the room's role list from the host's prepared characters.
void roles_build(server_state &state, const boot_digests &digests);

/// Sends the room's role list to one peer, or to everyone holding a slot.
void roles_send(server_state &state, std::uint32_t peer_id);

void roles_broadcast(server_state &state);

/// The role with the given character id.
server_role *role_find(server_state &state, std::string_view character_id);

server_role *role_of_peer(server_state &state, std::uint32_t peer_id);

/// The role whose room-owned presence is listed under `id`.
server_role *role_of_virtual(server_state &state, std::uint32_t id);

/// Binds a role to its new player, hands over its retained history and hides
/// its presence.
void roles_hold(server_state &state, server_role &role, server_peer &peer);

/// Lets go of a role and returns its presence to the map.
void roles_release(server_state &state, server_role &role);

/// Keeps a unique role's presence where its player stands.
void roles_mirror(server_state &state, const server_peer &peer);

/// Retains what a unique role's player says for its next player.
void roles_remember(server_state &state, const server_peer &peer,
                    std::string_view text, bool voiced,
                    bool preset_voiced = false);

/// Appends the room-owned presences nobody plays to a room snapshot.
void roles_fill_room(const server_state &state, message_room_state &room);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_OPS_H
