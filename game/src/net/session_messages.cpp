#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_messages_internal.h"

namespace manotete::game::net {
namespace {
/** Turns a guest away while the host has not reached its role cards, so nobody
    can look into a room that is still being set up. The client turns the key
    into its own language, the way it does for every rejection. */
void reject_unopened_room(session &session_data, std::uint32_t peer_id) {
    server_peer *peer = peer_find(*session_data.server_state, peer_id);

    if (peer == nullptr) {
        return;
    }

    const std::string text{
        engine::i18n::tr(engine::i18n::key::netHostPreparing)};

    message_reject reject{};

    wire_copy(reject.reason, sizeof(reject.reason),
              engine::i18n::key::netHostPreparing);

    session_data.server_state->send(peer_id, msg::Reject, &reject,
                                    sizeof(reject));

    /** The reason needs a moment on the wire before the peer goes: an immediate
        disconnect discards the reliable packet ENet has not sent yet. */
    peer->disconnect_at = SDL_GetTicks() + server_kick_delay_ms;

    engine::core::log_info(engine::i18n::key::logPlayerRejected, text.c_str());
}

void handle_client_message(session &session_data, std::uint32_t type,
                           const void *data, std::size_t size) {
    if (size < message_min_size(static_cast<msg>(type))) {
        return;
    }

    switch (static_cast<msg>(type)) {
    case msg::Chat:
    case msg::Broadcast:
    case msg::Voice:
    case msg::VoiceStatus:
        handle_chat_message(session_data, type, data, size);
        break;

    default:
        handle_room_message(session_data, type, data, size);
        break;
    }
}
} // namespace

void client_send_on(session &session_data, msg type, const void *data,
                    std::size_t size, std::uint32_t channel) {
    if (!session_data.client) {
        return;
    }

    session_data.client->send(
        {.peer = 1, .type = static_cast<std::uint32_t>(type)}, data, size,

        channel);
}

void client_send(session &session_data, msg type, const void *data,
                 std::size_t size) {
    client_send_on(session_data, type, data, size, 0);
}

void pump_upload_request(session &session_data) {
    std::shared_ptr<upload_job> job;

    {
        const std::lock_guard<std::mutex> lock(session_data.upload_mutex);

        if (session_data.upload_done.empty()) {
            return;
        }

        job = std::move(session_data.upload_done.front());
        session_data.upload_done.pop_front();
        session_data.upload_loading = false;
    }

    /** The room moved on while the file was being read, so these bytes are no
        longer wanted. */
    if (!session_data.client || !session_data.upload_data.empty()) {
        return;
    }

    if (!job->read) {
        set_error(session_data, engine::i18n::key::errResourceReadFailed);

        return;
    }

    if (job->data.size() > max_offer_bytes) {
        return;
    }

    if (hash_equals(job->digest.data(), job->requested.data())) {
        session_data.upload_data = std::move(job->data);
        session_data.upload_index = 0;

        session_data.upload_chunk_count = static_cast<std::uint32_t>(
            (session_data.upload_data.size() + chunk_size - 1) / chunk_size);

        std::memcpy(session_data.upload_hash.data(), job->requested.data(),
                    hash_size);

        return;
    }

    /** The file changed after it was offered, so the room is told the new
        content instead of receiving bytes that no longer match the catalog. */
    engine::core::log_warning(engine::i18n::key::logResourceChanged,
                              job->rel.c_str());

    owned_add(session_data, job->digest.data(), job->rel.c_str(),
              job->path.c_str(), static_cast<resource_kind>(job->kind),
              job->owner);

    message_upload_offer offer{};
    std::memcpy(offer.hash, job->digest.data(), hash_size);
    offer.size = static_cast<std::uint32_t>(job->data.size());
    offer.owner = job->owner;
    offer.kind = job->kind;
    wire_copy(offer.rel, sizeof(offer.rel), job->rel);

    client_send(session_data, msg::UploadOffer, &offer, sizeof(offer));
}

void handle_net_event(session &session_data, bool from_server,
                      engine::network::event_kind kind, std::uint32_t peer,
                      std::uint32_t type, const void *data, std::size_t size) {
    if (from_server) {
        if (!session_data.server_state) {
            return;
        }

        switch (kind) {
        case engine::network::event_kind::Connected: {
            client_connected(*session_data.server_state, peer);

            if (!session_data.server_state->room_open &&
                !session_data.server->peer_is_local(peer)) {
                reject_unopened_room(session_data, peer);
                return;
            }

            break;
        }
        case engine::network::event_kind::Disconnected:
        case engine::network::event_kind::ConnectFailed:
            client_disconnected(*session_data.server_state, peer);
            break;
        case engine::network::event_kind::Receive:
            receive(*session_data.server_state, peer, static_cast<msg>(type),
                    data, size);

            break;
        }

        return;
    }

    switch (kind) {
    case engine::network::event_kind::Connected: {
        session_data.client_connected = true;

        message_hello hello{};
        hello.version = protocol_version;

        wire_copy(hello.nickname, sizeof(hello.nickname),
                  session_data.game->settings.nickname);

        wire_copy(hello.game_version, sizeof(hello.game_version),
                  MANOTETE_PROJECT_VERSION);

        client_send(session_data, msg::Hello, &hello, sizeof(hello));
        break;
    }
    case engine::network::event_kind::ConnectFailed:
        set_error(session_data, engine::i18n::key::netConnectServerFailed);
        break;
    case engine::network::event_kind::Disconnected:
        if (session_data.current_stage != stage::Closed) {
            set_error(session_data, session_data.host
                                        ? engine::i18n::key::netRoomClosed
                                        : engine::i18n::key::netDisconnected);
        }

        break;
    case engine::network::event_kind::Receive:
        handle_client_message(session_data, type, data, size);
        break;
    }
}
} // namespace manotete::game::net
