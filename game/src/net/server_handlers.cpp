#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/server.h"

namespace manotete::game::net {
namespace {
/// An older hello ends after the protocol number, so a short packet is read
/// only as far as the version and never as the newer layout.
struct legacy_hello_version {
    std::uint32_t version;
};

static_assert(sizeof(legacy_hello_version) == 4);
} // namespace

void server_state::handle_query(server_peer &peer, const message_query &query) {
    if (peer.hello || peer.disconnect_at != 0) {
        return;
    }

    message_query_reply reply{};
    reply.token = query.token;
    reply.protocol = protocol_version;
    reply.players = member_count();

    wire_copy(reply.game_version, MANOTETE_PROJECT_VERSION);

    if (owner() != nullptr) {
        const int capacity = static_cast<int>(owner()->room().capacity);

        reply.capacity =
            capacity > 0 ? static_cast<std::uint32_t>(capacity) : 0;

        wire_copy(reply.room_name, owner()->room().room_name);
    }

    send(peer.id, msg::QueryReply, &reply, sizeof(reply));

    peer.disconnect_at = SDL_GetTicks() + server_query_drop_delay_ms;
} // namespace

void server_state::reject_peer(server_peer &peer, std::string_view reason,
                               bool warning) const {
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
    send(peer.id, msg::Reject, &reject, sizeof(reject));
    peer.disconnect_at = SDL_GetTicks() + server_kick_delay_ms;
}

void server_state::receive(std::uint32_t peer_id, msg type, const void *data,
                           std::size_t size) {
    server_peer *peer = peer_find(peer_id);

    if (peer == nullptr) {
        return;
    }

    const msg kind = type;

    if (kind == msg::Hello && size < sizeof(message_hello)) {
        if (peer->disconnect_at == 0 && size >= sizeof(legacy_hello_version)) {
            const auto *legacy =
                static_cast<const legacy_hello_version *>(data);

            if (legacy->version != protocol_version) {
                reject_peer(*peer, engine::i18n::key::netVersionMismatch, true);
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
        handle_hello(*peer, *static_cast<const message_hello *>(data));

        break;
    case msg::Query:
        handle_query(*peer, *static_cast<const message_query *>(data));

        break;
    case msg::UploadOffer:
        handle_offer(*peer, *static_cast<const message_upload_offer *>(data));

        break;
    case msg::UploadEnd:
        peer->manifest_done = true;
        service_uploads();
        try_accept();
        break;
    case msg::UploadDone:
        handle_upload_done(*peer);
        break;
    case msg::ResourcePart:
        handle_upload_part(
            *peer, *static_cast<const message_resource_part *>(data), size);

        break;
    case msg::ResourceNeed:
        handle_resource_need(*peer,
                             *static_cast<const message_resource_need *>(data));

        break;
    case msg::CatalogState:
        peer->missing =
            static_cast<const message_catalog_state *>(data)->missing;

        peer->catalog_state_seq = ++catalog_state_seq();

        // The missing count and its sequence always land, because the join
        // gate reads them; only the re-check is throttled, since every report
        // would otherwise re-read each player's character files.
        if (peer->state_change_due(SDL_GetTicks())) {
            try_accept();
        }

        break;
    case msg::Enter:
        handle_enter(*peer, *static_cast<const message_claim *>(data));

        break;
    case msg::Join:
        handle_join(*peer);
        break;
    case msg::Ready:
        peer->ready = true;
        try_accept();
        break;
    case msg::Chat:
        handle_chat(*peer, *static_cast<const message_chat *>(data));

        break;
    case msg::Move:
        handle_move(*peer, *static_cast<const message_move *>(data));

        break;
    case msg::Teleport:
        handle_teleport(*peer, *static_cast<const message_teleport *>(data));

        break;
    case msg::Stand:
        handle_stand(*peer, *static_cast<const message_stand *>(data));

        break;
    case msg::Expression:
        handle_expression(*peer,
                          *static_cast<const message_expression *>(data));

        break;
    case msg::AdminLogin:
        handle_admin_login(*peer,
                           *static_cast<const message_admin_login *>(data));

        break;
    case msg::Kick:
        handle_kick(*peer, *static_cast<const message_kick *>(data));

        break;
    case msg::Broadcast:
        handle_broadcast(*peer, *static_cast<const message_broadcast *>(data));

        break;
    case msg::BotAdd:
        handle_bot_add(*peer, *static_cast<const message_claim *>(data));

        break;
    case msg::BotListRequest:
        handle_bot_list(*peer);
        break;
    case msg::BotHistoryRequest:
        handle_bot_history(*peer,
                           *static_cast<const message_bot_request *>(data));

        break;
    case msg::Pong:
        handle_pong(*peer, *static_cast<const message_ping *>(data));

        break;
    case msg::ScriptAdd:
        handle_script_add(*peer,
                          *static_cast<const message_script_add *>(data));

        break;
    case msg::ScriptRemove:
        handle_script_remove(*peer,
                             *static_cast<const message_script_remove *>(data));

        break;
    case msg::ScriptPlay:
        handle_script_play(*peer,
                           *static_cast<const message_script_play *>(data));

        break;
    case msg::ScriptStop:
        handle_script_stop(*peer,
                           *static_cast<const message_script_stop *>(data));

        break;
    case msg::ItemListRequest:
        handle_item_list_request(*peer);
        break;
    case msg::ItemCreate:
        handle_item_create(*peer,
                           *static_cast<const message_item_record *>(data));

        break;
    case msg::ItemUpdate:
        handle_item_update(*peer,
                           *static_cast<const message_item_record *>(data));

        break;
    case msg::ItemDelete:
        handle_item_delete(*peer,
                           *static_cast<const message_item_delete *>(data));

        break;
    case msg::ItemAction:
        handle_item_action(
            *peer, *static_cast<const message_item_action_request *>(data));

        break;
    case msg::ItemSyncConfirm:
        handle_item_sync_confirm(
            *peer, *static_cast<const message_item_sync_confirm *>(data));

        break;
    default:
        break;
    }
}
} // namespace manotete::game::net
