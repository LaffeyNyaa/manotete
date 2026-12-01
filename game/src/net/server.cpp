#include "mano/game/net/server.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/network/host.h"

#include "mano/game/assets/voice.h"
#include "mano/game/data/model.h"

#include "mano/game/net/resource_store.h"

namespace mano::game::net {
namespace {

void broadcast_voice(server_state &state, std::uint32_t speaker,
                     std::int32_t scene_data, std::uint32_t sample_rate,
                     std::uint32_t utterance, const std::int16_t *samples,
                     std::uint32_t frame_count, bool last) {
    if (frame_count > 0 && (samples == nullptr || sample_rate == 0)) {
        return;
    }

    if (frame_count == 0 && !last) {
        return;
    }

    const std::size_t payload =
        static_cast<std::size_t>(frame_count) * sizeof(std::int16_t);

    std::vector<std::uint8_t> buffer(sizeof(message_voice) + payload);
    auto *message = reinterpret_cast<message_voice *>(buffer.data());
    message->speaker = speaker;
    message->scene = scene_data;
    message->sample_rate = sample_rate;
    message->frame_count = frame_count;
    message->utterance = utterance;
    message->flags = last ? voice_flag_last : 0U;

    if (payload > 0) {
        std::memcpy(buffer.data() + sizeof(message_voice), samples, payload);
    }

    state.broadcast(msg::Voice, buffer.data(), buffer.size(), true);
}

voice_status_phase wire_status_phase(assets::voice_status status) {
    switch (status) {
    case assets::voice_status::Translating:
        return voice_status_phase::Translating;
    case assets::voice_status::Synthesizing:
        return voice_status_phase::Synthesizing;
    default:
        return voice_status_phase::Clear;
    }
}

} // namespace

void broadcast_voice_status(server_state &state, std::uint32_t speaker,
                            std::int32_t scene, voice_status_phase phase) {
    message_voice_status message{};
    message.speaker = speaker;
    message.scene = scene;
    message.phase = static_cast<std::uint32_t>(phase);

    state.broadcast(msg::VoiceStatus, &message, sizeof(message), true);
}

server_state::server_state(mano::game::net::session &session_in,
                           const boot_digests &digests)
    : owner(&session_in) {
    const data::map *map_data = server_map(*this);

    if (map_data != nullptr && !map_data->thumbnail.empty()) {
        const std::string path = owner->game->data->path(map_data->thumbnail);

        if (const engine::core::sha256_digest *digest = digests.find(path)) {
            thumbnail_hash = *digest;
            has_thumbnail = true;
        }
    }

    roles_build(*this, digests);
}

void server_state::send(std::uint32_t peer, msg type, const void *data,
                        std::size_t size) {
    owner->server->send(peer, static_cast<std::uint32_t>(type), data, size, 0);
}

void server_state::send_bulk(std::uint32_t peer, msg type, const void *data,
                             std::size_t size) {
    owner->server->send(peer, static_cast<std::uint32_t>(type), data, size, 1);
}

void server_state::broadcast(msg type, const void *data, std::size_t size,
                             bool ingame_only) {
    for (const server_peer &peer : peers) {
        if (!holds_slot(peer) || (ingame_only && !peer.ingame)) {
            continue;
        }

        send(peer.id, type, data, size);
    }
}

std::unique_ptr<server_state> create(session &session_data,
                                     const boot_digests &digests) {
    return std::make_unique<server_state>(session_data, digests);
}

void client_connected(server_state &state, std::uint32_t peer_id) {
    if (peer_id == 0 || peer_find(state, peer_id) != nullptr) {
        return;
    }

    server_peer peer{};
    peer.id = peer_id;
    state.peers.push_back(std::move(peer));
}

void client_disconnected(server_state &state, std::uint32_t peer_id) {
    for (std::size_t index = 0; index < state.peers.size(); ++index) {
        if (state.peers[index].id == peer_id) {
            remove_peer(state, index);
            return;
        }
    }
}

void update(server_state &state) {
    session &session_data = *state.owner;
    const std::uint64_t now = SDL_GetTicks();

    if (session_data.voice) {
        assets::voice_chunk chunk;

        while (session_data.voice->poll(chunk)) {
            broadcast_voice(state, chunk.speaker, chunk.scene,
                            chunk.sample_rate, chunk.utterance,
                            chunk.samples.data(), chunk.frame_count,
                            chunk.last);
        }

        assets::voice_status_event status;

        while (session_data.voice->poll_status(status)) {
            broadcast_voice_status(state, status.speaker, status.scene,
                                   wire_status_phase(status.status));
        }
    }

    for (server_peer &peer : state.peers) {
        if (peer.disconnect_at != 0 && now >= peer.disconnect_at) {
            session_data.server->disconnect(peer.id);
        }
    }

    if (state.room_open) {
        advance_room_music(state);
    }

    /** A cached file only serves the room once the store verified its bytes on
        a worker, so a verified blob is picked up here. */
    for (server_resource &resource : state.resources) {
        if (resource.available || session_data.resources == nullptr) {
            continue;
        }

        if (!session_data.resources->cache_hit(resource.hash.data(),
                                               resource.rel, resource.size)) {
            continue;
        }

        resource.available = true;

        resource.path = session_data.resources->cache_file(resource.hash.data(),
                                                           resource.rel);
    }

    state.service_uploads();
    state.collect_reads();
    state.update_downloads();

    if (accept_pending(state)) {
        try_accept(state);
    }

    if (now - state.ping_ticks >= server_ping_interval_ms) {
        state.ping_ticks = now;

        for (server_peer &peer : state.peers) {
            if (!holds_slot(peer) || peer.ping_sent != 0) {
                continue;
            }

            message_ping ping{};
            ping.token = static_cast<std::uint32_t>(now);
            peer.ping_token = ping.token;
            peer.ping_sent = now;
            state.send(peer.id, msg::Ping, &ping, sizeof(ping));
        }
    }
}

void refresh_room(server_state &state) { broadcast_room(state); }

void open_room(server_state &state) {
    if (state.room_open) {
        return;
    }

    state.room_open = true;
    engine::core::log_info(engine::i18n::key::logRoomOpened);
    start_room_music(state);
}

void close_room(server_state &state, std::string_view reason_key) {
    if (!state.room_open) {
        return;
    }

    state.room_open = false;

    /** The key travels rather than the host's text, so every client shows the
        reason in its own language. */
    message_room_closed closed{};

    wire_copy(closed.reason, sizeof(closed.reason), reason_key);

    state.broadcast(msg::RoomClosed, &closed, sizeof(closed), false);

    if (state.owner != nullptr) {
        state.owner->flush();
    }

    stop_room_music(state);
}

} // namespace mano::game::net
