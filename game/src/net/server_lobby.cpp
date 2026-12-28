#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
namespace {}

join_admission server_state::mark_joined(server_peer &peer) {
    const join_admission admission =
        admit_member(peer.joined, member_count(), owner()->room().capacity);

    if (admission == join_admission::Full) {
        reject_peer(peer, engine::i18n::key::netRoomFull, false);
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

void server_state::deny_claim(server_peer &peer,
                              std::string_view character_id) const {
    message_role_denied denied{};
    wire_writer{denied.character_id}.copy(character_id);
    send(peer.id, msg::RoleDenied, &denied, sizeof(denied));

    engine::core::log_warning(engine::i18n::key::logRoleDenied,
                              static_cast<unsigned long long>(peer.id),
                              std::string(character_id).c_str());
}

bool server_state::claim_room_role(server_peer &peer,
                                   std::string_view character_id) {
    server_role *role = role_find(character_id);

    if (role == nullptr || (role->unique && role->holder != 0)) {
        deny_claim(peer, character_id);
        return false;
    }

    wire_writer{peer.info.character_id}.copy(role->character_id);

    wire_writer{peer.info.character_name}.copy(role->name);

    peer.info.color.at(0) = role->color.at(0);
    peer.info.color.at(1) = role->color.at(1);
    peer.info.color.at(2) = role->color.at(2);

    peer.info.resource_owner = 0;
    peer.entered = true;
    roles_hold(*role, peer);
    return true;
} // namespace

void server_state::handle_hello(server_peer &peer, const message_hello &hello) {
    // A peer that has already been told to leave cannot claim a place while
    // its disconnect waits for the rejection to reach it.
    if (peer.hello || peer.disconnect_at != 0) {
        return;
    }

    if (hello.version != protocol_version) {
        reject_peer(peer, engine::i18n::key::netVersionMismatch, true);
        return;
    }

    if (!game_version_matches(hello, MANOTETE_PROJECT_VERSION)) {
        reject_peer(peer, engine::i18n::key::netGameVersionMismatch, true);
        return;
    }

    // The room's capacity counts everyone in the single player list, so a
    // computer player already holds a slot of it like a peer does.
    if (admit_member(false, member_count(), owner()->room().capacity) ==
        join_admission::Full) {
        reject_peer(peer, engine::i18n::key::netRoomFull, false);
        return;
    }

    peer.hello = true;
    peer.info.id = peer.id;
    peer.info.resource_owner = 0;
    peer.info.scene = no_scene_wire;
    peer.info.ping = 0;
    peer.info.in_game = 0;
    peer.info.joined = 0;
    peer.info.synced = 0;
    peer.info.expression = 0;
    peer.info.stand = 0;
    const std::string_view supplied_uuid = wire_text(hello.player_uuid);

    if (!supplied_uuid.empty()) {
        wire_writer{peer.player_uuid}.copy(supplied_uuid);
    } else {
        const std::string fallback =
            std::string{"peer-"} + std::to_string(peer.id) + "-" +
            engine::platform::file::file_io::random_token(16);

        wire_writer{peer.player_uuid}.copy(fallback);
    }

    const std::string_view nickname = wire_text(hello.nickname);

    wire_writer{peer.info.nickname}.copy(
        nickname.empty() ? engine::i18n::tr(engine::i18n::key::defaultNickname)
                         : nickname);

    wire_writer{peer.info.character_id}.copy({});

    wire_writer{peer.info.character_name}.copy({});

    message_welcome welcome{};
    welcome.player_id = peer.id;
    welcome.capacity = owner()->room().capacity;
    welcome.voice_synthesis = owner()->room().voice_synthesis ? 1 : 0;
    welcome.voice_translation = owner()->room().voice_translation ? 1 : 0;
    welcome.has_thumbnail = has_thumbnail() ? 1 : 0;
    welcome.host_characters = room_host_roles() ? 1 : 0;
    welcome.bots_enabled = owner()->context().bots_allowed ? 1 : 0;

    welcome.voice_online =
        online_flag(owner()->room().voice_synthesis,
                    owner()->context().voice_backend.tts_online);

    welcome.mt_online = online_flag(owner()->room().voice_translation,
                                    owner()->context().voice_backend.mt_online);

    if (has_thumbnail()) {
        std::ranges::copy(thumbnail_hash(), welcome.thumbnail.begin());
    }

    wire_writer{welcome.room_name}.copy(owner()->room().room_name);

    wire_writer{welcome.map_id}.copy(owner()->room().map_id);

    wire_writer{welcome.map_name}.copy(owner()->room().map_name);

    send(peer.id, msg::Welcome, &welcome, sizeof(welcome));

    send_catalog(peer.id);
    roles_send(peer.id);
    broadcast_room();
}

void server_state::handle_join(server_peer &peer) {
    if (!peer.hello || peer.disconnect_at != 0 ||
        mark_joined(peer) != join_admission::Joined) {
        return;
    }

    item_list_for_join(peer);
    broadcast_room();
}

void server_state::handle_enter(server_peer &peer, const message_claim &claim) {
    if (!peer.hello || peer.entered || peer.disconnect_at != 0) {
        return;
    }

    // Entering implies membership, or a client that skipped the join message
    // would play in the room while missing from every player list. A full
    // room refuses the claim before any of it is applied.
    if (mark_joined(peer) == join_admission::Full) {
        return;
    }

    if (claim_empty(claim)) {
        peer.observer = true;
        peer.info.observer = 1;
        peer.info.resource_owner = 0;
        peer.entered = true;

        engine::core::log_info(engine::i18n::key::logObserverJoined,
                               static_cast<unsigned long long>(peer.id));

        item_list_for_join(peer);
        broadcast_room();
        try_accept();
        return;
    }

    const std::string character_id{wire_text(claim.character_id)};

    if (room_host_roles()) {
        if (!claim_room_role(peer, character_id)) {
            return;
        }
    } else {
        wire_writer{peer.info.character_id}.copy(character_id);

        wire_writer{peer.info.character_name}.copy(
            wire_text(claim.character_name));

        peer.info.color.at(0) = claim.color.at(0);
        peer.info.color.at(1) = claim.color.at(1);
        peer.info.color.at(2) = claim.color.at(2);

        peer.info.resource_owner = peer.id;
        peer.entered = true;
    }

    engine::core::log_info(engine::i18n::key::logRoleClaimed,
                           static_cast<unsigned long long>(peer.id),
                           character_id.c_str());

    item_list_for_join(peer);
    broadcast_room();
    roles_broadcast();
    try_accept();
}
} // namespace manotete::game::net
