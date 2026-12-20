#include "manotete/game/net/server.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/network/host.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_standing.h"

namespace manotete::game::net {
bool upload_budget_fits(std::size_t used, std::size_t bytes) {
    return bytes <= server_upload_budget_bytes &&
           used <= server_upload_budget_bytes - bytes;
}

bool state_change_due(std::uint64_t &last_ticks, std::uint64_t now) {
    if (last_ticks != 0 && now - last_ticks < server_state_change_interval_ms) {
        return false;
    }

    last_ticks = now;
    return true;
}

namespace {
void broadcast_voice(server_state &state, std::uint32_t speaker,
                     std::optional<std::int32_t> scene,
                     std::uint32_t sample_rate,
                     std::span<const std::int16_t> samples,
                     std::uint32_t frame_count, std::uint32_t utterance,
                     bool last) {
    if (frame_count > 0 && (sample_rate == 0 || samples.size() < frame_count)) {
        return;
    }

    if (frame_count == 0 && !last) {
        return;
    }

    server_detail::voice_stream_note_chunk(
        state, {.utterance = utterance, .speaker = speaker, .scene = scene},
        {.sample_rate = sample_rate, .frame_count = frame_count, .last = last},
        SDL_GetTicks());

    const std::size_t payload =
        static_cast<std::size_t>(frame_count) * sizeof(std::int16_t);

    // The buffer lives on the room and is reused across a frame's chunks: the
    // network layer copies a packet before it returns, so the same storage can
    // serve the next chunk.
    std::vector<std::uint8_t> &buffer = state.voice_buffer;

    buffer.resize(sizeof(message_voice) + payload);

    auto *message = std::bit_cast<message_voice *>(
        std::bit_cast<std::uintptr_t>(buffer.data()));

    message->speaker = speaker;
    // -1 is the wire contract value for "no scene".
    message->scene = scene.value_or(no_scene_wire);
    message->sample_rate = sample_rate;
    message->frame_count = frame_count;
    message->utterance = utterance;
    message->flags = last ? voice_flag_last : 0U;

    if (payload > 0) {
        std::memcpy(std::span<std::uint8_t>{buffer}
                        .subspan(sizeof(message_voice), payload)
                        .data(),
                    samples.data(), payload);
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

namespace server_detail {
void broadcast_voice_pcm(server_state &state, std::uint32_t speaker,
                         std::optional<std::int32_t> scene,
                         std::uint32_t sample_rate, const std::int16_t *samples,
                         std::uint32_t frame_count, std::uint32_t utterance,
                         bool last) {
    std::span<const std::int16_t> pcm;

    if (frame_count > 0 && samples != nullptr) {
        pcm = std::span<const std::int16_t>(samples, frame_count);
    }

    broadcast_voice(state, speaker, scene, sample_rate, pcm, frame_count,
                    utterance, last);
}
} // namespace server_detail

void broadcast_voice_status(server_state &state,
                            const assets::voice_status_event &event) {
    message_voice_status message{};
    message.speaker = event.speaker;
    message.scene = event.scene;
    message.phase = static_cast<std::uint32_t>(wire_status_phase(event.status));

    state.broadcast(msg::VoiceStatus, &message, sizeof(message), true);
}

server_state::server_state(manotete::game::net::session &session_in,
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

    bots_provider = owner->bots_provider;
    bots_model = owner->bots_model;
    bots_key = owner->bots_key;

    // The brains call the online chat model on workers, so a room with
    // computer players needs its own small pool; a room without runs without
    // one.
    if (owner->bots_allowed) {
        bot_tasks = std::make_unique<engine::core::task_pool>(2);
    }

    roles_build(*this, digests);
}

void server_state::send(std::uint32_t peer, msg type, const void *data,
                        std::size_t size) const {
    owner->server->send(
        {.peer = peer, .type = static_cast<std::uint32_t>(type)}, data, size,
        0);
}

void server_state::send_bulk(std::uint32_t peer, msg type, const void *data,
                             std::size_t size) const {
    owner->server->send(
        {.peer = peer, .type = static_cast<std::uint32_t>(type)}, data, size,
        1);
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
        if (state.peers.at(index).id == peer_id) {
            remove_peer(state, index);
            return;
        }
    }
}

namespace {
void pump_voice_streams(server_state &state, session &session_data) {
    if (!session_data.voice) {
        return;
    }

    assets::voice_chunk chunk;

    while (session_data.voice->poll(chunk)) {
        const std::span<const std::int16_t> pcm(chunk.samples);

        broadcast_voice(state, chunk.speaker, chunk.scene, chunk.sample_rate,
                        pcm, chunk.frame_count, chunk.utterance, chunk.last);
    }

    assets::voice_status_event status;

    while (session_data.voice->poll_status(status)) {
        broadcast_voice_status(state, status);
    }
}

/// A cached file only serves the room once the store verified its bytes on
/// a worker, so a verified blob is picked up here — but on a schedule, not
/// every frame: a missing file doubles its wait up to the ceiling, while the
/// bots' admission check keeps a row they actually wait on at the base
/// interval, so polling hundreds of not-yet-arrived files never taxes the room
/// each frame and a waiting bot still admits the frame its file lands.
void pick_up_verified_resources(server_state &state, session &session_data) {
    if (session_data.resources == nullptr) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    for (server_resource &resource : state.resources) {
        if (resource.available) {
            continue;
        }

        if (now - resource.check_ticks < resource.check_delay_ms) {
            continue;
        }

        resource.check_ticks = now;

        if (!session_data.resources->cache_hit(
                std::as_bytes(std::span(resource.hash)), resource.rel,
                resource.size)) {
            resource.check_delay_ms = std::min<std::uint32_t>(
                resource.check_delay_ms * 2, server_resource_check_max_ms);

            continue;
        }

        resource.check_delay_ms = server_resource_check_interval_ms;
        resource.available = true;

        resource.path = session_data.resources->cache_file(
            std::as_bytes(std::span(resource.hash)), resource.rel);

        state.announce_available(resource);
    }
}

void ping_peer(server_state &state, server_peer &peer, std::uint64_t now) {
    if (peer.ping_sent != 0) {
        // A connection that never answers its heartbeat is a zombie:
        // it would keep its slot and its transfers forever, so the
        // room drops it the same way a failed handshake is dropped.
        if (now - peer.ping_sent > server_ping_timeout_ms) {
            peer.disconnect_at = now + server_kick_delay_ms;

            engine::core::log_warning(engine::i18n::key::logPeerTimedOut,
                                      static_cast<unsigned long long>(peer.id));
        }

        return;
    }

    message_ping ping{};
    ping.token = static_cast<std::uint32_t>(now);
    peer.ping_token = ping.token;
    peer.ping_sent = now;
    state.send(peer.id, msg::Ping, &ping, sizeof(ping));
}
} // namespace

void update(server_state &state) {
    session &session_data = *state.owner;
    const std::uint64_t now = SDL_GetTicks();

    // Opening the frame with a new number gives the first room broadcast of
    // the frame its immediate slot; everything merged after it waits for the
    // frame-end flush.
    ++state.room_frame;

    pump_voice_streams(state, session_data);

    server_detail::update_preset_voices(state);

    for (server_peer &peer : state.peers) {
        if (peer.disconnect_at != 0 && now >= peer.disconnect_at) {
            session_data.server->disconnect(peer.id);
        }
    }

    // A running playback owns the room's music, so the playlist neither
    // advances nor starts a track under it.
    if (state.room_open && !state.script_playback.active) {
        advance_room_music(state);
    }

    pick_up_verified_resources(state, session_data);

    state.service_uploads();
    state.collect_reads();
    state.update_downloads();
    collect_local_publishes(state);

    server_detail::collect_script_publishes(state);
    server_detail::update_script_playback(state);
    server_detail::script_refresh_list(state);

    // A finished brain call's pool node is freed here; the result itself was
    // already published, and a room queues one call after another.
    while (state.bot_tasks != nullptr && state.bot_tasks->poll()) {
    }

    // The passes above are where resources get or lose their last reference:
    // the prune runs only after all of them, so no pointer taken this frame
    // survives across it.
    if (now - state.reclaim_ticks >= server_reclaim_interval_ms) {
        state.reclaim_ticks = now;
        state.reclaim_resources();
    }

    if (now - state.memory_log_ticks >= server_memory_log_interval_ms) {
        state.memory_log_ticks = now;
        state.log_memory();
    }

    // A resource can become available anywhere in the passes above, so the
    // bots' admission check runs after all of them; the brains drive on the
    // server thread right after.
    bot_update(state);

    // The snapshot the room deferred this frame — a merged event or a command
    // flood — ships once its last full broadcast is old enough.
    if (state.room_dirty &&
        now - state.room_broadcast_ticks >= server_room_broadcast_interval_ms) {
        broadcast_room(state);
    }

    if (accept_pending(state)) {
        try_accept(state);
    }

    if (now - state.ping_ticks >= server_ping_interval_ms) {
        state.ping_ticks = now;

        for (server_peer &peer : state.peers) {
            if (holds_slot(peer)) {
                ping_peer(state, peer, now);
            }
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

    // The room's brains must stop before the room tears down under them,
    // since every bot leaves with it.
    for (server_bot &bot : state.bots) {
        bot_brain_detach(bot);
    }

    // A running playback must not outlive its room; stopping it here needs no
    // ScriptState broadcast, because the RoomClosed below sends everybody
    // home, and no music resume, because the room ends either way.
    state.script_playback = {};

    // The key travels rather than the host's text, so every client shows the
    // reason in its own language.
    message_room_closed closed{};

    wire_copy(closed.reason, reason_key);

    state.broadcast(msg::RoomClosed, &closed, sizeof(closed), false);

    if (state.owner != nullptr) {
        state.owner->flush();
    }

    stop_room_music(state);
}

namespace server_detail {
std::string presence_name(const message_player &info) {
    const std::string_view character = wire_text(info.character_name);

    if (!character.empty()) {
        return std::string{character};
    }

    return std::string{wire_text(info.nickname)};
}

std::uint8_t online_flag(bool enabled, bool online) {
    return enabled && online ? 1 : 0;
}
} // namespace server_detail

server_peer *peer_find(server_state &state, std::uint32_t id) {
    for (server_peer &peer : state.peers) {
        if (peer.id == id) {
            return &peer;
        }
    }

    return nullptr;
}

bool holds_slot(const server_peer &peer) {
    return peer.hello && peer.disconnect_at == 0;
}

const data::map *server_map(const server_state &state) {
    const session &session_data = *state.owner;

    if (session_data.map_index >= session_data.game->data->maps().size()) {
        return nullptr;
    }

    return &session_data.game->data->maps().at(session_data.map_index);
}

message_room_state room_snapshot(const session &session_data,
                                 const server_state &state) {
    message_room_state room{};
    wire_copy(room.room_name, session_data.room_name);
    wire_copy(room.map_id, session_data.map_id);
    wire_copy(room.map_name, session_data.map_name);
    room.capacity = session_data.capacity;
    room.global_music_index = session_data.global_music_index;
    room.voice_synthesis = session_data.voice_synthesis ? 1 : 0;
    room.voice_translation = session_data.voice_translation ? 1 : 0;

    room.voice_online = server_detail::online_flag(
        session_data.voice_synthesis, session_data.voice_backend.tts_online);

    room.mt_online = server_detail::online_flag(
        session_data.voice_translation, session_data.voice_backend.mt_online);

    const bool fish_online = session_data.voice_backend.tts_online &&
                             session_data.voice_backend.online.tts_provider ==
                                 engine::online::fishaudio_provider_id;

    room.voice_fish = fish_online ? 1 : 0;

    const bool tone_online =
        session_data.voice_synthesis &&
        assets::tts_supports_tone({
            .provider = session_data.voice_backend.online.tts_provider,
            .model = session_data.voice_backend.online.tts_model,
        });

    room.voice_tone = tone_online ? 1 : 0;

    for (const server_peer &peer : state.peers) {
        if (!holds_slot(peer) || !peer.joined || room.count >= max_players) {
            continue;
        }

        room.players.at(room.count++) = peer.info;
    }

    roles_fill_room(state, room);
    bot_fill_room(state, room);

    return room;
}

void broadcast_room(server_state &state) {
    // The frame already shipped a snapshot: the change rides the next merged
    // one instead of broadcasting the same players twice.
    if (state.room_frame == state.room_flushed_frame) {
        state.room_dirty = true;
        return;
    }

    const message_room_state room = room_snapshot(*state.owner, state);

    state.room_packet.clear();
    encode_room_state(room, state.room_packet);

    state.broadcast(msg::RoomState, state.room_packet.data(),
                    state.room_packet.size(), false);

    state.room_flushed_frame = state.room_frame;
    state.room_broadcast_ticks = SDL_GetTicks();
    state.room_dirty = false;
}

void request_room_refresh(server_state &state) {
    // A peer command never claims the frame's immediate slot: the flood of
    // them is exactly what the merge exists to absorb, so the refresh only
    // marks the snapshot pending.
    state.room_dirty = true;
    state.room_flushed_frame = state.room_frame;
}

void remove_peer(server_state &state, std::size_t index) {
    server_peer &peer = state.peers.at(index);
    const std::uint32_t id = peer.id;
    const message_player departed = peer.info;

    // Only a peer standing in the map was one the bots could perceive, so a
    // member lost on the join screen or while loading was never there.
    if (peer.ingame && !peer.observer) {
        bot_observe_leave(state, server_detail::presence_name(peer.info), id);
    }

    // The voice this peer still had playing ends with it, so a bot waiting on
    // that audio must stop waiting.
    server_detail::voice_stream_forget_speaker(state, id);

    const std::uint32_t owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : id;

    const bool was_member = peer.hello || peer.joined;

    if (peer.uploading) {
        if (server_resource *resource = state.resource_find(
                std::as_bytes(std::span(peer.uploading_hash)));
            resource != nullptr) {
            state.drop_incoming(*resource);
        }

        peer.uploading = false;
        peer.uploading_hash.fill(0);
    }

    server_detail::script_uploader_left(state, id);

    std::erase_if(state.catalog, [owner](const server_catalog_entry &entry) {
        return entry.owner == owner;
    });

    // Rows shifted under the recordings, so both tables are re-recorded.
    rebuild_rows(state);

    // A serving-only host has no local client to receive the CatalogRemove
    // below, so the mirror store it keeps for its own room is reclaimed here
    // instead of waiting for a message it never gets.
    if (state.owner != nullptr && state.owner->resources != nullptr) {
        state.owner->resources->remove_owner(owner);
    }

    server_role *role = role_of_peer(state, id);

    if (role != nullptr) {
        roles_release(state, *role);
    }

    state.peers.erase(state.peers.begin() + static_cast<std::ptrdiff_t>(index));

    // Whoever stood with the departing player keeps standing with the rest of
    // its group: a member lost to a disconnect or a kick hands the group to
    // one of the members that remain instead of dissolving it. A player that
    // held a unique role already handed its group to the character's presence
    // above.
    standing_leave(state, departed);

    // A computer player still waiting for this peer's character can never
    // finish syncing, so it leaves through the ordinary removal path and its
    // slot returns to the room instead of being retried forever.
    for (const std::uint32_t bot_id : orphaned_bot_ids(state.bots, id)) {
        bot_remove(state, bot_id);
    }

    // Only this peer's catalog rows and transfers could still reference the
    // resources it provided, so they are dropped before the room announces
    // the removal.
    state.reclaim_resources();

    if (was_member) {
        message_catalog_remove remove{};
        remove.owner = owner;
        state.broadcast(msg::CatalogRemove, &remove, sizeof(remove), false);
        broadcast_room(state);

        if (role != nullptr) {
            roles_broadcast(state);
        }
    }

    state.service_uploads();
    try_accept(state);
}
} // namespace manotete::game::net
