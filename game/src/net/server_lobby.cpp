#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {

/** Records that a peer entered the room, so every later snapshot lists it and
    the capacity counts it. The capacity is checked here rather than at one
    message, so no path can make a peer a member into a room that already
    filled up. */
join_admission mark_joined(server_state &state, server_peer &peer) {
    const join_admission admission =
        admit_member(peer.joined, member_count(state), state.owner->capacity);

    if (admission == join_admission::Full) {
        server_detail::reject_peer(state, peer, engine::i18n::key::netRoomFull);
        return admission;
    }

    if (admission == join_admission::AlreadyMember) {
        return admission;
    }

    peer.joined = true;
    peer.info.joined = 1;

    engine::core::log_info(engine::i18n::key::logPlayerJoined,
                           static_cast<unsigned long long>(peer.id));

    return admission;
}

/** Tells a player that the role it asked for is not available. */
void deny_claim(server_state &state, server_peer &peer,
                std::string_view character_id) {
    message_role_denied denied{};
    wire_copy(denied.character_id, sizeof(denied.character_id), character_id);
    state.send(peer.id, msg::RoleDenied, &denied, sizeof(denied));

    engine::core::log_warning(engine::i18n::key::logRoleDenied,
                              static_cast<unsigned long long>(peer.id),
                              std::string(character_id).c_str());
}

/** Binds a room-provided role, or refuses the claim when it is taken. */
bool claim_room_role(server_state &state, server_peer &peer,
                     std::string_view character_id) {
    server_role *role = role_find(state, character_id);

    if (role == nullptr || (role->unique && role->holder != 0)) {
        deny_claim(state, peer, character_id);
        return false;
    }

    wire_copy(peer.info.character_id, sizeof(peer.info.character_id),
              role->character_id);

    wire_copy(peer.info.character_name, sizeof(peer.info.character_name),
              role->name);

    peer.info.color[0] = role->color[0];
    peer.info.color[1] = role->color[1];
    peer.info.color[2] = role->color[2];

    peer.info.resource_owner = 0;
    peer.entered = true;
    roles_hold(state, *role, peer);
    return true;
}

} // namespace

namespace server_detail {

void handle_hello(server_state &state, server_peer &peer,
                  const message_hello &hello) {
    /** A peer that has already been told to leave cannot claim a place while
        its disconnect waits for the rejection to reach it. */
    if (peer.hello || peer.disconnect_at != 0) {
        return;
    }

    if (hello.version != protocol_version) {
        reject_peer(state, peer, engine::i18n::key::netVersionMismatch);
        return;
    }

    if (!game_version_matches(hello, MANOTETE_PROJECT_VERSION)) {
        reject_peer(state, peer, engine::i18n::key::netGameVersionMismatch);
        return;
    }

    /** The room's capacity counts everyone in the single player list, so a
        computer player already holds a slot of it like a peer does. */
    if (admit_member(false, member_count(state), state.owner->capacity) ==
        join_admission::Full) {
        reject_peer(state, peer, engine::i18n::key::netRoomFull);
        return;
    }

    peer.hello = true;
    peer.info.id = peer.id;
    peer.info.resource_owner = 0;
    peer.info.scene = -1;
    peer.info.ping = 0;
    peer.info.in_game = 0;
    peer.info.joined = 0;
    peer.info.synced = 0;
    peer.info.expression = 0;
    peer.info.stand = 0;
    const std::string_view nickname = wire_text(hello.nickname, name_capacity);

    wire_copy(peer.info.nickname, sizeof(peer.info.nickname),
              nickname.empty()
                  ? engine::i18n::tr(engine::i18n::key::defaultNickname)
                  : nickname);

    wire_copy(peer.info.character_id, sizeof(peer.info.character_id), {});

    wire_copy(peer.info.character_name, sizeof(peer.info.character_name), {});

    message_welcome welcome{};
    welcome.player_id = peer.id;
    welcome.capacity = state.owner->capacity;
    welcome.voice_synthesis = state.owner->voice_synthesis ? 1 : 0;
    welcome.voice_translation = state.owner->voice_translation ? 1 : 0;
    welcome.has_thumbnail = state.has_thumbnail ? 1 : 0;
    welcome.host_characters = state.host_characters ? 1 : 0;
    welcome.bots_enabled = state.owner->bots_allowed ? 1 : 0;

    welcome.voice_online = online_flag(state.owner->voice_synthesis,
                                       state.owner->voice_backend.tts_online);

    welcome.mt_online = online_flag(state.owner->voice_translation,
                                    state.owner->voice_backend.mt_online);

    if (state.has_thumbnail) {
        std::copy(state.thumbnail_hash.begin(), state.thumbnail_hash.end(),
                  welcome.thumbnail);
    }

    wire_copy(welcome.room_name, sizeof(welcome.room_name),
              state.owner->room_name);

    wire_copy(welcome.map_id, sizeof(welcome.map_id), state.owner->map_id);

    wire_copy(welcome.map_name, sizeof(welcome.map_name),
              state.owner->map_name);

    state.send(peer.id, msg::Welcome, &welcome, sizeof(welcome));

    state.send_catalog(peer.id);
    roles_send(state, peer.id);
    broadcast_room(state);
}

/** A client tells the room it clicked into it, which is the moment it becomes
    a member: merely previewing the room on the join screen does not count. */
void handle_join(server_state &state, server_peer &peer) {
    if (!peer.hello || peer.disconnect_at != 0 ||
        mark_joined(state, peer) != join_admission::Joined) {
        return;
    }

    broadcast_room(state);
}

/** Binds the claimed character to the peer and lets it enter the room. An
    empty claim joins as an observer, which plays no character. */
void handle_enter(server_state &state, server_peer &peer,
                  const message_claim &claim) {
    if (!peer.hello || peer.entered || peer.disconnect_at != 0) {
        return;
    }

    /** Entering implies membership, or a client that skipped the join message
        would play in the room while missing from every player list. A full
        room refuses the claim before any of it is applied. */
    if (mark_joined(state, peer) == join_admission::Full) {
        return;
    }

    if (claim_empty(claim)) {
        peer.observer = true;
        peer.info.observer = 1;
        peer.info.resource_owner = 0;
        peer.entered = true;

        engine::core::log_info(engine::i18n::key::logObserverJoined,
                               static_cast<unsigned long long>(peer.id));

        broadcast_room(state);
        try_accept(state);
        return;
    }

    const std::string character_id{wire_text(claim.character_id, id_capacity)};

    if (state.host_characters) {
        if (!claim_room_role(state, peer, character_id)) {
            return;
        }
    } else {
        wire_copy(peer.info.character_id, sizeof(peer.info.character_id),
                  character_id);

        wire_copy(peer.info.character_name, sizeof(peer.info.character_name),
                  wire_text(claim.character_name, name_capacity));

        peer.info.color[0] = claim.color[0];
        peer.info.color[1] = claim.color[1];
        peer.info.color[2] = claim.color[2];

        peer.info.resource_owner = peer.id;
        peer.entered = true;
    }

    engine::core::log_info(engine::i18n::key::logRoleClaimed,
                           static_cast<unsigned long long>(peer.id),
                           character_id.c_str());

    broadcast_room(state);
    roles_broadcast(state);
    try_accept(state);
}

} // namespace server_detail

} // namespace manotete::game::net
