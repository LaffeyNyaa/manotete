#include "manotete/game/net/session_messages.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/item/item_identity.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_messages::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_messages::session_messages(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_messages::~session_messages() = default;

namespace {
/// Turns a guest away while the host has not reached its role cards, so nobody
/// can look into a room that is still being set up. The client turns the key
/// into its own language, the way it does for every rejection.
/// @param peer_id Count or index used by peer id.
/// @throws std::bad_alloc when allocating, formatting or logging.
} // namespace

void session_messages::reject_unopened_room(std::uint32_t peer_id) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    server_peer *peer = ctx.server_state->peer_find(peer_id);

    if (peer == nullptr) {
        return;
    }

    const std::string text{
        engine::i18n::tr(engine::i18n::key::netHostPreparing)};

    message_reject reject{};

    wire_copy(reject.reason, engine::i18n::key::netHostPreparing);

    ctx.server_state->send(peer_id, msg::Reject, &reject, sizeof(reject));

    // The reason needs a moment on the wire before the peer goes: an immediate
    // disconnect discards the reliable packet ENet has not sent yet.
    peer->disconnect_at = SDL_GetTicks() + server_kick_delay_ms;

    engine::core::log_info(engine::i18n::key::logPlayerRejected, text.c_str());
}

void session_messages::handle_client_message(std::uint32_t type,
                                             const void *data,
                                             std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const msg kind = msg_from_wire(type);

    if (size < message_min_size(kind)) {
        return;
    }

    switch (kind) {
    case msg::Chat:
    case msg::Broadcast:
    case msg::Voice:
    case msg::VoiceStatus:
        session_.handle_chat_message(type, data, size);
        break;

    default:
        session_.handle_room_message(type, data, size);
        break;
    }
}

void session_messages::client_send_on(msg type, const void *data,
                                      std::size_t size, std::uint32_t channel) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.client) {
        return;
    }

    ctx.client->send({.peer = 1, .type = static_cast<std::uint32_t>(type)},
                     data, size, channel);
}

void session_messages::client_send(msg type, const void *data,
                                   std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.client_send_on(type, data, size, 0);
}

void session_messages::pump_upload_request() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::shared_ptr<upload_job> job;

    {
        const std::scoped_lock lock(ctx.upload_mutex);

        if (ctx.upload_done.empty()) {
            return;
        }

        job = std::move(ctx.upload_done.front());
        ctx.upload_done.pop_front();
        ctx.upload_loading = false;
    }

    // The room moved on while the file was being read, so these bytes are no
    // longer wanted.
    if (!ctx.client || !ctx.upload_data.empty()) {
        return;
    }

    if (!job->read) {
        session_.set_error(engine::i18n::key::errResourceReadFailed);
        return;
    }

    if (job->data.size() > max_offer_bytes) {
        return;
    }

    if (hash_equals(std::as_bytes(std::span(job->digest)),
                    std::as_bytes(std::span(job->requested)))) {
        ctx.upload_data = std::move(job->data);
        ctx.upload_index = 0;

        ctx.upload_chunk_count = static_cast<std::uint32_t>(
            (ctx.upload_data.size() + chunk_size - 1) / chunk_size);

        std::memcpy(ctx.upload_hash.data(), job->requested.data(), hash_size);

        return;
    }

    // The file changed after it was offered, so the room is told the new
    // content instead of receiving bytes that no longer match the catalog.
    engine::core::log_warning(engine::i18n::key::logResourceChanged,
                              job->rel.c_str());

    [[maybe_unused]] const owned_resource *added = session_.owned_add(
        std::as_bytes(std::span(job->digest)), job->rel, job->path,
        static_cast<resource_kind>(job->kind), job->owner);

    message_upload_offer offer{};
    std::memcpy(offer.hash.data(), job->digest.data(), hash_size);
    offer.size = static_cast<std::uint32_t>(job->data.size());
    offer.owner = job->owner;
    offer.kind = job->kind;
    wire_copy(offer.rel, job->rel);

    session_.client_send(msg::UploadOffer, &offer, sizeof(offer));
}

void session_messages::handle_net_event(bool from_server,
                                        engine::network::event_kind kind,
                                        std::uint32_t peer, std::uint32_t type,
                                        const void *data, std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (from_server) {
        if (!ctx.server_state) {
            return;
        }

        switch (kind) {
        case engine::network::event_kind::Connected: {
            ctx.server_state->client_connected(peer);

            if (!ctx.server_state->room_open() &&
                !ctx.server->peer_is_local(peer)) {
                session_.reject_unopened_room(peer);
                return;
            }

            break;
        }
        case engine::network::event_kind::Disconnected:
        case engine::network::event_kind::ConnectFailed:
            ctx.server_state->client_disconnected(peer);
            break;
        case engine::network::event_kind::Receive:
            ctx.server_state->receive(peer, msg_from_wire(type), data, size);

            break;
        }

        return;
    }

    switch (kind) {
    case engine::network::event_kind::Connected: {
        ctx.client_connected = true;

        message_hello hello{};
        hello.version = protocol_version;

        wire_copy(hello.nickname, ctx.game->settings().nickname);

        wire_copy(hello.game_version, MANOTETE_PROJECT_VERSION);

        // The item system keys every held item to this machine's persistent
        // UUID, so an unreadable identity file must not abort the handshake:
        // the room still works without one, and the UUID only decides which
        // items count as this player's.
        try {
            wire_copy(hello.player_uuid,
                      item::item_identity::instance().uuid());
        } catch (const std::exception &) {
            hello.player_uuid.fill('\0');
        }

        session_.client_send(msg::Hello, &hello, sizeof(hello));
        break;
    }
    case engine::network::event_kind::ConnectFailed:
        session_.set_error(engine::i18n::key::netConnectServerFailed);
        break;
    case engine::network::event_kind::Disconnected:
        if (ctx.current_stage != stage::Closed) {
            session_.set_error(ctx.host ? engine::i18n::key::netRoomClosed
                                        : engine::i18n::key::netDisconnected);
        }

        break;
    case engine::network::event_kind::Receive:
        session_.handle_client_message(type, data, size);
        break;
    }
}
} // namespace manotete::game::net
