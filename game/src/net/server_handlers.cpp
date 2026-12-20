#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/// An older hello ends after the protocol number, so a short packet is read
/// only as far as the version and never as the newer layout.
struct legacy_hello_version {
    std::uint32_t version;
};

static_assert(sizeof(legacy_hello_version) == 4);

/// Answers a join screen's probe and schedules the peer's removal. A probe
/// never enters the room, so it holds no slot: the reply is the only thing the
/// peer is here for, and the room keeps the connection just long enough for
/// that reply to drain.
void handle_query(server_state &state, server_peer &peer,
                  const message_query &query) {
    if (peer.hello || peer.disconnect_at != 0) {
        return;
    }

    message_query_reply reply{};
    reply.token = query.token;
    reply.protocol = protocol_version;
    reply.players = member_count(state);

    wire_copy(reply.game_version, MANOTETE_PROJECT_VERSION);

    if (state.owner != nullptr) {
        const int capacity = static_cast<int>(state.owner->capacity);

        reply.capacity =
            capacity > 0 ? static_cast<std::uint32_t>(capacity) : 0;

        wire_copy(reply.room_name, state.owner->room_name);
    }

    state.send(peer.id, msg::QueryReply, &reply, sizeof(reply));

    peer.disconnect_at = SDL_GetTicks() + server_query_drop_delay_ms;
}
} // namespace

namespace server_detail {
void reject_peer(server_state &state, server_peer &peer,
                 std::string_view reason, bool warning) {
    const std::string text{engine::i18n::tr(reason)};

    if (warning) {
        engine::core::log_warning(engine::i18n::key::logPlayerRejected,
                                  text.c_str());
    } else {
        engine::core::log_info(engine::i18n::key::logPlayerRejected,
                               text.c_str());
    }

    message_reject reject{};
    wire_copy(reject.reason, reason);
    state.send(peer.id, msg::Reject, &reject, sizeof(reject));
    peer.disconnect_at = SDL_GetTicks() + server_kick_delay_ms;
}
} // namespace server_detail

void receive(server_state &state, std::uint32_t peer_id, msg type,
             const void *data, std::size_t size) {
    server_peer *peer = peer_find(state, peer_id);

    if (peer == nullptr) {
        return;
    }

    const msg kind = type;

    if (kind == msg::Hello && size < sizeof(message_hello)) {
        if (peer->disconnect_at == 0 && size >= sizeof(legacy_hello_version)) {
            const auto *legacy =
                static_cast<const legacy_hello_version *>(data);

            if (legacy->version != protocol_version) {
                server_detail::reject_peer(
                    state, *peer, engine::i18n::key::netVersionMismatch, true);

                return;
            }
        }

        return;
    }

    if (size < message_min_size(kind)) {
        return;
    }

    switch (kind) {
    case msg::Hello:
        server_detail::handle_hello(state, *peer,
                                    *static_cast<const message_hello *>(data));

        break;
    case msg::Query:
        handle_query(state, *peer, *static_cast<const message_query *>(data));

        break;
    case msg::UploadOffer:
        server_detail::handle_offer(
            state, *peer, *static_cast<const message_upload_offer *>(data));

        break;
    case msg::UploadEnd:
        peer->manifest_done = true;
        state.service_uploads();
        try_accept(state);
        break;
    case msg::UploadDone:
        state.handle_upload_done(*peer);
        break;
    case msg::ResourcePart:
        state.handle_upload_part(
            *peer, *static_cast<const message_resource_part *>(data), size);

        break;
    case msg::ResourceNeed:
        state.handle_resource_need(
            *peer, *static_cast<const message_resource_need *>(data));

        break;
    case msg::CatalogState:
        peer->missing =
            static_cast<const message_catalog_state *>(data)->missing;

        peer->catalog_state_seq = ++state.catalog_state_seq;

        try_accept(state);
        break;
    case msg::Enter:
        server_detail::handle_enter(state, *peer,
                                    *static_cast<const message_claim *>(data));

        break;
    case msg::Join:
        server_detail::handle_join(state, *peer);
        break;
    case msg::Ready:
        peer->ready = true;
        try_accept(state);
        break;
    case msg::Chat:
        server_detail::handle_chat(state, *peer,
                                   *static_cast<const message_chat *>(data));

        break;
    case msg::Move:
        server_detail::handle_move(state, *peer,
                                   *static_cast<const message_move *>(data));

        break;
    case msg::Teleport:
        server_detail::handle_teleport(
            state, *peer, *static_cast<const message_teleport *>(data));

        break;
    case msg::Stand:
        server_detail::handle_stand(state, *peer,
                                    *static_cast<const message_stand *>(data));

        break;
    case msg::Expression:
        server_detail::handle_expression(
            state, *peer, *static_cast<const message_expression *>(data));

        break;
    case msg::AdminLogin:
        server_detail::handle_admin_login(
            state, *peer, *static_cast<const message_admin_login *>(data));

        break;
    case msg::Kick:
        server_detail::handle_kick(state, *peer,
                                   *static_cast<const message_kick *>(data));

        break;
    case msg::Broadcast:
        server_detail::handle_broadcast(
            state, *peer, *static_cast<const message_broadcast *>(data));

        break;
    case msg::BotAdd:
        server_detail::handle_bot_add(
            state, *peer, *static_cast<const message_claim *>(data));

        break;
    case msg::BotListRequest:
        server_detail::handle_bot_list(state, *peer);
        break;
    case msg::BotHistoryRequest:
        server_detail::handle_bot_history(
            state, *peer, *static_cast<const message_bot_request *>(data));

        break;
    case msg::Pong:
        server_detail::handle_pong(state, *peer,
                                   *static_cast<const message_ping *>(data));

        break;
    case msg::ScriptAdd:
        server_detail::handle_script_add(
            state, *peer, *static_cast<const message_script_add *>(data));

        break;
    case msg::ScriptRemove:
        server_detail::handle_script_remove(
            state, *peer, *static_cast<const message_script_remove *>(data));

        break;
    case msg::ScriptPlay:
        server_detail::handle_script_play(
            state, *peer, *static_cast<const message_script_play *>(data));

        break;
    case msg::ScriptStop:
        server_detail::handle_script_stop(
            state, *peer, *static_cast<const message_script_stop *>(data));

        break;
    default:
        break;
    }
}
} // namespace manotete::game::net
