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
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_standing.h"

namespace manotete::game::net {
bool upload_budget_fits(std::size_t used, std::size_t bytes) {
    return bytes <= server_upload_budget_bytes &&
           used <= server_upload_budget_bytes - bytes;
}

bool server_peer::state_change_due(std::uint64_t now) {
    if (state_change_ticks != 0 &&
        now - state_change_ticks < server_state_change_interval_ms) {
        return false;
    }

    state_change_ticks = now;
    return true;
}

bool server_peer::offer_due(std::uint64_t now) {
    // A joining client ships its whole manifest as a burst of offers, so a bare
    // interval would stretch a legitimate sync into minutes. Each interval
    // hands out a fresh budget instead: a normal manifest fits inside it, while
    // a client that keeps offering past the budget is slowed to the interval.
    if (offer_ticks == 0 ||
        now - offer_ticks >= server_state_change_interval_ms) {
        offer_ticks = now;
        offer_credit = server_offer_burst_limit;
    }

    if (offer_credit == 0) {
        return false;
    }

    --offer_credit;
    return true;
}

namespace {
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

void server_state::broadcast_voice(std::uint32_t speaker,
                                   std::optional<std::int32_t> scene,
                                   std::uint32_t sample_rate,
                                   std::span<const std::int16_t> samples,
                                   std::uint32_t frame_count,
                                   std::uint32_t utterance, bool last) {
    if (frame_count > 0 && (sample_rate == 0 || samples.size() < frame_count)) {
        return;
    }

    if (frame_count == 0 && !last) {
        return;
    }

    voice_stream_note_chunk(
        {.utterance = utterance, .speaker = speaker, .scene = scene},
        {.sample_rate = sample_rate, .frame_count = frame_count, .last = last},
        SDL_GetTicks());

    const std::size_t payload =
        static_cast<std::size_t>(frame_count) * sizeof(std::int16_t);

    // The buffer lives on the room and is reused across a frame's chunks: the
    // network layer copies a packet before it returns, so the same storage can
    // serve the next chunk.
    std::vector<std::uint8_t> &buffer = voice_buffer();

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

    broadcast(msg::Voice, buffer.data(), buffer.size(), true);
} // namespace

namespace server_detail {}

void server_state::broadcast_voice_pcm(std::uint32_t speaker,
                                       std::optional<std::int32_t> scene,
                                       std::uint32_t sample_rate,
                                       const std::int16_t *samples,
                                       std::uint32_t frame_count,
                                       std::uint32_t utterance, bool last) {
    std::span<const std::int16_t> pcm;

    if (frame_count > 0 && samples != nullptr) {
        pcm = std::span<const std::int16_t>(samples, frame_count);
    }

    broadcast_voice(speaker, scene, sample_rate, pcm, frame_count, utterance,
                    last);
} // namespace server_detail

void server_state::broadcast_voice_status(
    const assets::voice_status_event &event) {
    message_voice_status message{};
    message.speaker = event.speaker;
    message.scene = event.scene;
    message.phase = static_cast<std::uint32_t>(wire_status_phase(event.status));

    broadcast(msg::VoiceStatus, &message, sizeof(message), true);
}

void server_state::send(std::uint32_t peer, msg type, const void *data,
                        std::size_t size) const {
    owner()->context().server->send(
        {.peer = peer, .type = static_cast<std::uint32_t>(type)}, data, size,
        0);
}

void server_state::send_bulk(std::uint32_t peer, msg type, const void *data,
                             std::size_t size) const {
    owner()->context().server->send(
        {.peer = peer, .type = static_cast<std::uint32_t>(type)}, data, size,
        1);
}

void server_state::broadcast(msg type, const void *data, std::size_t size,
                             bool ingame_only) {
    // A whole-room snapshot is the one reliable message the room may drop for a
    // peer: it replaces the entire picture, so the newest copy alone is enough
    // and the next one resends it. Everything else — a player's action, a chat
    // line, a catalog row that is only ever announced once — must still be
    // queued, or the peer would silently lose it.
    const bool droppable_snapshot = type == msg::RoomState;

    for (server_peer &peer : peers()) {
        if (!holds_slot(peer) || (ingame_only && !peer.ingame)) {
            continue;
        }

        if (droppable_snapshot && snapshot_backlogged(peer.id)) {
            peer.room_snapshot_due = true;
            continue;
        }

        if (droppable_snapshot) {
            peer.room_snapshot_due = false;
        }

        send(peer.id, type, data, size);
    }
}

std::unique_ptr<server_state> server_ops::create(session &session_data,
                                                 const boot_digests &digests) {
    return std::make_unique<server_state>(session_data, digests);
}

void server_state::client_connected(std::uint32_t peer_id) {
    if (peer_id == 0 || peer_find(peer_id) != nullptr) {
        return;
    }

    // ENet's own capacity is the hard backstop; refusing a connection beyond
    // the slot count here keeps the per-peer tables from growing past what the
    // room was sized for, instead of relying on ENet to drop it unseen.
    const std::size_t tracked_limit =
        static_cast<std::size_t>(owner()->room().capacity) + lobby_viewer_slots;

    if (peers().size() >= tracked_limit) {
        owner()->context().server->disconnect(peer_id);
        return;
    }

    server_peer peer{};
    peer.id = peer_id;
    peer.connected_ticks = SDL_GetTicks();
    peers().push_back(std::move(peer));
}

void server_state::client_disconnected(std::uint32_t peer_id) {
    for (std::size_t index = 0; index < peers().size(); ++index) {
        if (peers().at(index).id == peer_id) {
            remove_peer(index);
            return;
        }
    }
}

namespace {}

void server_state::pump_voice_streams(session &session_data) {
    if (!session_data.context().voice) {
        return;
    }

    assets::voice_chunk chunk;

    while (session_data.context().voice->poll(chunk)) {
        const std::span<const std::int16_t> pcm(chunk.samples);

        broadcast_voice(chunk.speaker, chunk.scene, chunk.sample_rate, pcm,
                        chunk.frame_count, chunk.utterance, chunk.last);
    }

    assets::voice_status_event status;

    while (session_data.context().voice->poll_status(status)) {
        broadcast_voice_status(status);
    }
}

void server_state::pick_up_verified_resources(session &session_data) {
    if (session_data.context().resources == nullptr) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    for (server_resource &resource : resources()) {
        if (resource.available) {
            continue;
        }

        if (now - resource.check_ticks < resource.check_delay_ms) {
            continue;
        }

        resource.check_ticks = now;

        if (!session_data.context().resources->cache_hit(
                std::as_bytes(std::span(resource.hash)), resource.rel,
                resource.size)) {
            resource.check_delay_ms = std::min<std::uint32_t>(
                resource.check_delay_ms * 2, server_resource_check_max_ms);

            continue;
        }

        resource.check_delay_ms = server_resource_check_interval_ms;
        resource.available = true;

        resource.path = session_data.context().resources->cache_file(
            std::as_bytes(std::span(resource.hash)), resource.rel);

        announce_available(resource);
    }
}

void server_state::ping_peer(server_peer &peer, std::uint64_t now) const {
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
    send(peer.id, msg::Ping, &ping, sizeof(ping));
} // namespace

void server_state::update() {
    session &session_data = *owner();
    const std::uint64_t now = SDL_GetTicks();

    // Opening the frame with a new number gives the first room broadcast of
    // the frame its immediate slot; everything merged after it waits for the
    // frame-end flush.
    ++room_frame();

    pump_voice_streams(session_data);

    update_preset_voices();

    for (server_peer &peer : peers()) {
        if (peer.disconnect_at != 0 && now >= peer.disconnect_at) {
            session_data.context().server->disconnect(peer.id);
        }
    }

    // A running playback owns the room's music, so the playlist neither
    // advances nor starts a track under it.
    if (room_open() && !script_playback().active) {
        advance_room_music();
    }

    pick_up_verified_resources(session_data);

    service_uploads();
    collect_reads();
    update_downloads();
    collect_local_publishes();
    item_update(now);

    collect_script_publishes();
    update_script_playback();
    script_refresh_list();

    // A finished brain call's pool node is freed here; the result itself was
    // already published, and a room queues one call after another.
    while (bot_tasks() != nullptr && bot_tasks()->poll()) {
    }

    // The passes above are where resources get or lose their last reference:
    // the prune runs only after all of them, so no pointer taken this frame
    // survives across it.
    if (now - reclaim_ticks() >= server_reclaim_interval_ms) {
        reclaim_ticks() = now;
        reclaim_resources();
    }

    if (now - memory_log_ticks() >= server_memory_log_interval_ms) {
        memory_log_ticks() = now;
        log_memory();
    }

    // A resource can become available anywhere in the passes above, so the
    // bots' admission check runs after all of them; the brains drive on the
    // server thread right after.
    bot_update();

    // The snapshot the room deferred this frame — a merged event or a command
    // flood — ships once its last full broadcast is old enough.
    if (room_dirty() &&
        now - room_broadcast_ticks() >= server_room_broadcast_interval_ms) {
        broadcast_room();
    }

    flush_room_snapshots();

    if (accept_pending()) {
        try_accept();
    }

    if (now - ping_ticks() >= server_ping_interval_ms) {
        ping_ticks() = now;

        for (server_peer &peer : peers()) {
            if (holds_slot(peer)) {
                ping_peer(peer, now);
            } else if (!peer.hello && peer.disconnect_at == 0 &&
                       now - peer.connected_ticks >=
                           server_handshake_timeout_ms) {
                // Nobody beats for a peer that has not said Hello, so one that
                // never does would sit on its slot and transfers forever; it
                // leaves like any other zombie instead.
                peer.disconnect_at = now + server_kick_delay_ms;

                engine::core::log_warning(
                    engine::i18n::key::logPeerTimedOut,
                    static_cast<unsigned long long>(peer.id));
            }
        }
    }
}

void server_state::refresh_room() { broadcast_room(); }

void server_state::open_room() {
    if (room_open()) {
        return;
    }

    room_open() = true;
    engine::core::log_info(engine::i18n::key::logRoomOpened);
    start_room_music();
}

void server_state::close_room(std::string_view reason_key) {
    if (!room_open()) {
        return;
    }

    room_open() = false;

    // The room's brains must stop before the room tears down under them,
    // since every bot leaves with it.
    for (server_bot &bot : bots()) {
        server_bot_ops::bot_brain_detach(bot);
    }

    // A running playback must not outlive its room; stopping it here needs no
    // ScriptState broadcast, because the RoomClosed below sends everybody
    // home, and no music resume, because the room ends either way.
    script_playback() = {};

    // The key travels rather than the host's text, so every client shows the
    // reason in its own language.
    message_room_closed closed{};

    wire_copy(closed.reason, reason_key);

    broadcast(msg::RoomClosed, &closed, sizeof(closed), false);

    if (owner() != nullptr) {
        owner()->flush();
    }

    stop_room_music();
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

server_peer *server_state::peer_find(std::uint32_t id) {
    for (server_peer &peer : peers()) {
        if (peer.id == id) {
            return &peer;
        }
    }

    return nullptr;
}

bool holds_slot(const server_peer &peer) {
    return peer.hello && peer.disconnect_at == 0;
}

const data::map *server_state::server_map() const {
    const session &session_data = *owner();

    if (session_data.context().map_index >=
        session_data.context().game->data()->maps().size()) {
        return nullptr;
    }

    return &session_data.context().game->data()->maps().at(
        session_data.context().map_index);
}

message_room_state
server_state::room_snapshot(const session &session_data) const {
    message_room_state room{};
    wire_copy(room.room_name, session_data.room().room_name);
    wire_copy(room.map_id, session_data.room().map_id);
    wire_copy(room.map_name, session_data.room().map_name);
    room.capacity = session_data.room().capacity;
    room.global_music_index = session_data.room().global_music_index;
    room.voice_synthesis = session_data.room().voice_synthesis ? 1 : 0;
    room.voice_translation = session_data.room().voice_translation ? 1 : 0;

    room.voice_online = server_detail::online_flag(
        session_data.room().voice_synthesis,
        session_data.context().voice_backend.tts_online);

    room.mt_online = server_detail::online_flag(
        session_data.room().voice_translation,
        session_data.context().voice_backend.mt_online);

    const bool fish_online =
        session_data.context().voice_backend.tts_online &&
        session_data.context().voice_backend.online.tts_provider ==
            engine::online::fishaudio_provider_id;

    room.voice_fish = fish_online ? 1 : 0;

    const bool tone_online =
        session_data.room().voice_synthesis &&
        assets::tts_supports_tone({
            .provider =
                session_data.context().voice_backend.online.tts_provider,
            .model = session_data.context().voice_backend.online.tts_model,
        });

    room.voice_tone = tone_online ? 1 : 0;

    for (const server_peer &peer : peers()) {
        if (!holds_slot(peer) || !peer.joined || room.count >= max_players) {
            continue;
        }

        room.players.at(room.count++) = peer.info;
    }

    roles_fill_room(room);
    bot_fill_room(room);

    return room;
}

void server_state::broadcast_room() {
    // The frame already shipped a snapshot: the change rides the next merged
    // one instead of broadcasting the same players twice.
    if (room_frame() == room_flushed_frame()) {
        room_dirty() = true;
        return;
    }

    const message_room_state room = room_snapshot(*owner());

    room_packet().clear();
    protocol_wire::encode_room_state(room, room_packet());

    // The shared gate in `broadcast` decides per peer whether this snapshot is
    // droppable, so the room builds it once and lets a backlogged link pick up
    // the next one.
    broadcast(msg::RoomState, room_packet().data(), room_packet().size(),
              false);

    room_flushed_frame() = room_frame();
    room_broadcast_ticks() = SDL_GetTicks();
    room_dirty() = false;
}

bool server_state::snapshot_backlogged(std::uint32_t peer) const {
    const session *session_data = owner();

    if (session_data == nullptr || session_data->context().server == nullptr) {
        return false;
    }

    return session_data->context().server->queued_bytes(
               {.peer = peer, .cap = server_snapshot_backlog_bytes}) >=
           server_snapshot_backlog_bytes;
}

void server_state::flush_room_snapshots() {
    // The encode is the expensive half, so it runs only once a skipped peer has
    // actually drained; a room still waiting on every backlogged peer does no
    // work here.
    const bool drained =
        std::ranges::any_of(peers(), [this](const server_peer &peer) {
            return peer.room_snapshot_due && !snapshot_backlogged(peer.id);
        });

    if (!drained) {
        return;
    }

    room_packet().clear();
    protocol_wire::encode_room_state(room_snapshot(*owner()), room_packet());

    for (server_peer &peer : peers()) {
        if (!peer.room_snapshot_due || snapshot_backlogged(peer.id)) {
            continue;
        }

        peer.room_snapshot_due = false;

        send(peer.id, msg::RoomState, room_packet().data(),
             room_packet().size());
    }
}

void server_state::request_room_refresh() {
    // A peer command never claims the frame's immediate slot: the flood of
    // them is exactly what the merge exists to absorb, so the refresh only
    // marks the snapshot pending.
    room_dirty() = true;
    room_flushed_frame() = room_frame();
}

void server_state::remove_peer(std::size_t index) {
    server_peer &peer = peers().at(index);
    const std::uint32_t id = peer.id;
    const message_player departed = peer.info;

    if (peer.ingame && !peer.observer) {
        item_remember_scene(peer);
    }

    // Only a peer standing in the map was one the bots could perceive, so a
    // member lost on the join screen or while loading was never there.
    if (peer.ingame && !peer.observer) {
        bot_observe_leave(server_detail::presence_name(peer.info), id);
    }

    // The voice this peer still had playing ends with it, so a bot waiting on
    // that audio must stop waiting.
    voice_stream_forget_speaker(id);

    const std::uint32_t owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : id;

    const bool was_member = peer.hello || peer.joined;

    if (peer.uploading) {
        if (server_resource *resource =
                resource_find(std::as_bytes(std::span(peer.uploading_hash)));
            resource != nullptr) {
            drop_incoming(*resource);
        }

        peer.uploading = false;
        peer.uploading_hash.fill(0);
    }

    script_uploader_left(id);

    std::erase_if(catalog(), [owner](const server_catalog_entry &entry) {
        return entry.owner == owner;
    });

    for (server_catalog_entry &entry : catalog()) {
        if (entry.provider == id) {
            entry.provider = 0;
        }
    }

    // Rows shifted under the recordings, so both tables are re-recorded.
    rebuild_rows();

    // A serving-only host has no local client to receive the CatalogRemove
    // below, so the mirror store it keeps for its own room is reclaimed here
    // instead of waiting for a message it never gets.
    if (this->owner() != nullptr &&
        this->owner()->context().resources != nullptr) {
        this->owner()->context().resources->remove_owner(owner);
    }

    server_role *role = role_of_peer(id);

    if (role != nullptr) {
        roles_release(*role);
    }

    peers().erase(peers().begin() + static_cast<std::ptrdiff_t>(index));
    item_peer_left(id);

    // Whoever stood with the departing player keeps standing with the rest of
    // its group: a member lost to a disconnect or a kick hands the group to
    // one of the members that remain instead of dissolving it. A player that
    // held a unique role already handed its group to the character's presence
    // above.
    standing_leave(departed);

    // A computer player still waiting for this peer's character can never
    // finish syncing, so it leaves through the ordinary removal path and its
    // slot returns to the room instead of being retried forever.
    for (const std::uint32_t bot_id : orphaned_bot_ids(bots(), id)) {
        bot_remove(bot_id);
    }

    // Only this peer's catalog rows and transfers could still reference the
    // resources it provided, so they are dropped before the room announces
    // the removal.
    reclaim_resources();

    if (was_member) {
        message_catalog_remove remove{};
        remove.owner = owner;
        broadcast(msg::CatalogRemove, &remove, sizeof(remove), false);
        broadcast_room();

        if (role != nullptr) {
            roles_broadcast();
        }
    }

    service_uploads();
    try_accept();
}
} // namespace manotete::game::net
