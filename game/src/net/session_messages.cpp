#include "mano/game/net/session.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/library_index.h"
#include "mano/game/net/resource_store.h"
#include "mano/game/net/server.h"
#include "mano/game/play/presentation.h"
#include "mano/game/recording/recorder.h"

namespace mano::game::net {
namespace {

/** Takes one catalogued resource into the local store. A file this machine
    provides is always read from its own directory, never from a cached copy of
    the same bytes: the voice work counts prepared samples by path, so a second
    path for one sample would clone that sample twice. */
void resolve_catalog_entry(session &session_data,
                           const message_catalog_entry &entry) {
    if (entry.kind >
        static_cast<std::uint8_t>(resource_kind::CharacterPresetVoice)) {
        engine::core::log_warning(engine::i18n::key::logCatalogKind,
                                  static_cast<unsigned long long>(entry.kind));

        return;
    }

    const int index = session_data.resources->add(
        entry.hash, entry.size, entry.owner, entry.kind,
        wire_text(entry.rel, rel_capacity));

    if (index < 0) {
        return;
    }

    resource_entry *resource =
        session_data.resources->at(static_cast<std::size_t>(index));

    if (resource == nullptr) {
        return;
    }

    /** Only a resource the room's server already holds may be requested; the
        rest can only be uploaded first, and asking for them would just be
        ignored. A later readiness notice flips this on. */
    resource->fetchable = entry.available != 0;

    const bool provided_here =
        entry.owner == self_resource_owner(session_data) ||
        (session_data.host && entry.owner == 0);

    if (provided_here) {
        const owned_resource *owned =
            owned_find_rel(session_data, resource->rel);

        if (owned != nullptr && hash_equals(owned->hash.data(), entry.hash)) {
            session_data.resources->set_path(index, owned->path);
        }
    }

    /** A manual import of the same content already sits in this machine's
        library, so the room reads that file instead of downloading a copy. */
    if (!resource->available && session_data.library != nullptr &&
        session_data.library->ready()) {
        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), resource->hash.data(), digest.size());

        const std::string path = session_data.library->find(digest);

        if (!path.empty()) {
            session_data.resources->set_path(index, path);
        }
    }

    if (session_data.thumbnail_path.empty() &&
        session_data.has_thumbnail_hash &&
        hash_equals(entry.hash, session_data.thumbnail_hash.data()) &&
        resource->available) {
        session_data.thumbnail_path = resource->path;
    }
}

/** Resolves a ResourcePart's hash to the store entry that still needs those
    bytes. Identical content may be catalogued under more than one owner or
    name, and two names with different extensions resolve to different cache
    files, so a copy can still be missing after another one finished; the
    transfer goes to the copy already receiving it, or else to the first copy
    that is still missing. Returns -1 when every copy is present. */
int chunk_target(const session &session_data,
                 const std::uint8_t hash[hash_size]) {
    int missing = -1;

    for (std::size_t index = 0; index < session_data.resources->entries.size();
         ++index) {
        const resource_entry &entry = session_data.resources->entries[index];

        if (!hash_equals(entry.hash.data(), hash)) {
            continue;
        }

        if (session_data.resources->downloading(static_cast<int>(index))) {
            return static_cast<int>(index);
        }

        if (!entry.available && missing < 0) {
            missing = static_cast<int>(index);
        }
    }

    return missing;
}

void apply_roles(session &session_data, const message_roles &payload) {
    session_data.role_catalog.clear();

    const std::vector<data::character> &characters =
        session_data.game->data->characters();

    const std::size_t count =
        SDL_min(static_cast<std::size_t>(payload.count), max_roles);

    for (std::size_t index = 0; index < count; ++index) {
        const message_role_entry &entry = payload.roles[index];

        playable_role role;
        role.id = std::string(wire_text(entry.character_id, id_capacity));
        role.name = std::string(wire_text(entry.character_name, name_capacity));

        role.color = {entry.color[0], entry.color[1], entry.color[2]};

        role.unique = entry.unique != 0;
        role.taken = entry.taken != 0;

        if (entry.has_preview != 0) {
            std::memcpy(role.preview_hash.data(), entry.preview, hash_size);
            role.has_preview_hash = true;
        }

        if (session_data.host) {
            for (std::size_t local = 0; local < characters.size(); ++local) {
                if (characters[local].id != role.id) {
                    continue;
                }

                role.has_local = true;
                role.local_index = local;

                if (!characters[local].expressions.empty()) {
                    role.preview = core::absolute_path(
                        *session_data.game,
                        characters[local].expressions.front().sprite);
                }

                break;
            }
        }

        session_data.role_catalog.push_back(std::move(role));
    }

    refresh_role_previews(session_data);
}

void handle_client_message(session &session_data, std::uint32_t type,
                           const void *data, std::size_t size) {
    if (size < message_min_size(static_cast<msg>(type))) {
        return;
    }

    switch (type) {
    case static_cast<std::uint32_t>(msg::Welcome): {
        const message_welcome *welcome =
            static_cast<const message_welcome *>(data);

        session_data.self_id = welcome->player_id;

        session_data.room_name =
            std::string(wire_text(welcome->room_name, name_capacity));

        session_data.map_id =
            std::string(wire_text(welcome->map_id, id_capacity));

        session_data.map_name =
            std::string(wire_text(welcome->map_name, name_capacity));

        session_data.capacity = welcome->capacity;
        session_data.voice_synthesis = welcome->voice_synthesis != 0;
        session_data.voice_translation = welcome->voice_translation != 0;
        session_data.voice_backend.tts_online = welcome->voice_online != 0;
        session_data.voice_backend.mt_online = welcome->mt_online != 0;
        session_data.host_characters = welcome->host_characters != 0;
        session_data.bots_enabled = welcome->bots_enabled != 0;
        session_data.welcome_received = true;
        session_data.has_thumbnail_hash = welcome->has_thumbnail != 0;

        if (session_data.has_thumbnail_hash) {
            std::memcpy(session_data.thumbnail_hash.data(), welcome->thumbnail,
                        hash_size);
        }

        if (session_data.host) {
            queue_manifest(session_data);
        }

        try_send_claim(session_data);

        break;
    }

    case static_cast<std::uint32_t>(msg::Reject): {
        const message_reject *reject =
            static_cast<const message_reject *>(data);

        set_error(session_data, wire_text(reject->reason, reason_capacity));
        break;
    }

    case static_cast<std::uint32_t>(msg::RoomClosed): {
        const message_room_closed *closed =
            static_cast<const message_room_closed *>(data);

        session_data.joined = false;
        set_error(session_data, wire_text(closed->reason, reason_capacity));
        break;
    }

    case static_cast<std::uint32_t>(msg::RoomState): {
        const message_room_state &room =
            *static_cast<const message_room_state *>(data);

        apply_room_state(session_data, room);

        if (session_data.game->recorder != nullptr) {
            session_data.game->recorder->capture_room(room);
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::CatalogEntry): {
        resolve_catalog_entry(
            session_data, *static_cast<const message_catalog_entry *>(data));

        break;
    }

    case static_cast<std::uint32_t>(msg::CatalogEnd): {
        session_data.catalog_complete = true;
        break;
    }

    case static_cast<std::uint32_t>(msg::CatalogRemove): {
        const message_catalog_remove *remove =
            static_cast<const message_catalog_remove *>(data);

        session_data.resources->remove_owner(remove->owner);
        break;
    }

    case static_cast<std::uint32_t>(msg::UploadRequest): {
        if (!session_data.upload_data.empty() || session_data.upload_loading) {
            break;
        }

        const message_upload_request *request =
            static_cast<const message_upload_request *>(data);

        const owned_resource *owned =
            owned_find_hash(session_data, request->hash);

        if (owned == nullptr) {
            break;
        }

        auto job = std::make_shared<upload_job>();

        job->rel = owned->rel;
        job->path = owned->path;
        job->kind = owned->kind;
        job->owner = owned->owner;
        std::memcpy(job->requested.data(), request->hash, hash_size);

        session *owner = &session_data;
        session_data.upload_loading = true;

        /** The file is read and re-hashed away from the frame loop: the room
            gets its answer only after the bytes proved they still are what was
            offered. */
        const bool submitted = session_data.hashes->submit([owner, job]() {
            try {
                job->data = engine::platform::file::read(job->path);
            } catch (const std::exception &) {
                job->data.clear();
            }

            job->read = !job->data.empty();

            if (job->read) {
                const engine::core::sha256_digest digest =
                    engine::core::sha256(job->data.data(), job->data.size());

                std::memcpy(job->digest.data(), digest.data(), hash_size);
            }

            const std::lock_guard<std::mutex> lock(owner->upload_mutex);
            owner->upload_done.push_back(job);
        });

        if (!submitted) {
            session_data.upload_loading = false;
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::UploadDone): {
        session_data.uploads_done = true;
        break;
    }

    case static_cast<std::uint32_t>(msg::ResourceReady): {
        const message_resource_ready *ready =
            static_cast<const message_resource_ready *>(data);

        const int index = session_data.resources->find_hash(ready->hash);

        if (index >= 0) {
            session_data.resources->at(static_cast<std::size_t>(index))
                ->fetchable = true;
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::ResourcePart): {
        const message_resource_part *part =
            static_cast<const message_resource_part *>(data);

        const std::size_t payload = size - sizeof(*part);

        if (payload != part->bytes) {
            return;
        }

        const int index = chunk_target(session_data, part->hash);

        if (index < 0) {
            return;
        }

        resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(index));

        if (entry == nullptr || entry->available) {
            return;
        }

        bool completed = false;

        const std::uint8_t *bytes =
            static_cast<const std::uint8_t *>(data) + sizeof(*part);

        const bool accepted = session_data.resources->receive_chunk(
            index, part->chunk_index, part->chunk_count, part->total_size,
            part->chunk_index * static_cast<std::uint32_t>(chunk_size), bytes,
            static_cast<std::uint32_t>(payload), &completed);

        if (!accepted) {
            engine::core::log_warning(
                engine::i18n::key::logResourceChunkRejected,
                entry->rel.c_str());

            session_data.resources->reset_download(index);
            return;
        }

        session_data.speed_received_bytes += payload;

        if (completed) {
            session_data.resources->refresh();

            if (session_data.has_thumbnail_hash &&
                session_data.thumbnail_path.empty() &&
                hash_equals(part->hash, session_data.thumbnail_hash.data())) {
                session_data.thumbnail_path = entry->path;
            }
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::Chat): {
        const message_chat &chat = *static_cast<const message_chat *>(data);

        handle_chat(session_data, chat);

        const session_player *speaker = session_data.player_by_id(chat.speaker);

        if (session_data.game->recorder != nullptr && speaker != nullptr) {
            session_data.game->recorder->capture_chat(chat,
                                                      speaker->info.scene);
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::Broadcast): {
        const message_broadcast &broadcast =
            *static_cast<const message_broadcast *>(data);

        const std::string text{wire_text(broadcast.text, chat_capacity)};

        if (!text.empty()) {
            play::handle_broadcast(session_data, text);

            if (session_data.game->recorder != nullptr) {
                session_data.game->recorder->capture_broadcast(broadcast);
            }
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::Voice): {
        const message_voice *message = static_cast<const message_voice *>(data);
        const std::size_t frame_count = message->frame_count;
        const bool last = (message->flags & voice_flag_last) != 0;

        if ((frame_count == 0 && !last) ||
            (frame_count > 0 && message->sample_rate == 0) ||
            message->speaker == 0 || message->scene < 0 ||
            static_cast<std::size_t>(message->scene) >=
                session_data.map.scenes.size() ||
            frame_count > (size - sizeof(*message)) / sizeof(std::int16_t)) {
            return;
        }

        engine::media::clip clip;

        if (session_data.game->recorder != nullptr) {
            const std::int16_t *samples =
                frame_count > 0 ? reinterpret_cast<const std::int16_t *>(
                                      static_cast<const std::uint8_t *>(data) +
                                      sizeof(*message))
                                : nullptr;

            session_data.game->recorder->capture_voice(*message, samples,
                                                       frame_count);
        }

        if (frame_count > 0) {
            try {
                clip = engine::media::from_pcm16(
                    reinterpret_cast<const std::int16_t *>(
                        static_cast<const std::uint8_t *>(data) +
                        sizeof(*message)),
                    frame_count, static_cast<int>(message->sample_rate));
            } catch (const std::exception &) {
                return;
            }
        }

        retain_voice_chunk(session_data, message->utterance,
                           static_cast<int>(message->sample_rate),
                           clip.samples.data(), clip.samples.size(), last);

        if (frame_count > 0 &&
            session_data.player_by_id(message->speaker) == nullptr) {
            return;
        }

        const session_scene &source =
            session_data.map.scenes[static_cast<std::size_t>(message->scene)];

        session_data.game->audio->append_voice(
            message->speaker, message->utterance, clip, source.position.data(),
            last, message->scene, source.indoor_echo,
            session_data.game->session.get());

        break;
    }

    case static_cast<std::uint32_t>(msg::VoiceStatus): {
        const message_voice_status *message =
            static_cast<const message_voice_status *>(data);

        if (message->speaker == 0 ||
            message->phase >
                static_cast<std::uint32_t>(voice_status_phase::Synthesizing) ||
            message->scene < 0 ||
            static_cast<std::size_t>(message->scene) >=
                session_data.map.scenes.size() ||
            session_data.player_by_id(message->speaker) == nullptr) {
            return;
        }

        if (session_data.game->recorder != nullptr) {
            session_data.game->recorder->capture_voice_status(*message);
        }

        session_data.voice_status.speaker = message->speaker;
        session_data.voice_status.scene = message->scene;

        session_data.voice_status.phase =
            static_cast<voice_status_phase>(message->phase);

        break;
    }

    case static_cast<std::uint32_t>(msg::ChatRejected): {
        handle_chat_rejected(session_data,
                             *static_cast<const message_chat_rejected *>(data));

        break;
    }

    case static_cast<std::uint32_t>(msg::Cooldown): {
        const message_cooldown *cooldown =
            static_cast<const message_cooldown *>(data);

        if (cooldown->scene >= 0 &&
            cooldown->scene < static_cast<std::int32_t>(max_scenes)) {
            const std::uint64_t remaining =
                SDL_min(cooldown->remaining_ms, server_chat_cooldown_ms);

            session_data
                .cooldown_until[static_cast<std::size_t>(cooldown->scene)] =
                static_cast<std::uint64_t>(SDL_GetTicks()) + remaining;
        }

        session_data.chat_pending = false;
        break;
    }

    case static_cast<std::uint32_t>(msg::Roles): {
        apply_roles(session_data, *static_cast<const message_roles *>(data));
        break;
    }

    case static_cast<std::uint32_t>(msg::RoleDenied): {
        engine::core::log_warning(
            engine::i18n::key::logRoleRefused,
            static_cast<unsigned long long>(session_data.self_id));

        session_data.claim = {};
        session_data.claim_requested = false;
        session_data.claim_sent = false;
        session_data.current_stage = stage::Preview;
        break;
    }

    case static_cast<std::uint32_t>(msg::RoleHistory): {
        const message_history *header =
            static_cast<const message_history *>(data);

        const std::size_t count =
            std::min<std::size_t>(header->count, history_restore_limit);

        if (size <
            sizeof(message_history) + count * sizeof(message_history_line)) {
            return;
        }

        restore_history(session_data,
                        reinterpret_cast<const message_history_line *>(
                            static_cast<const std::uint8_t *>(data) +
                            sizeof(message_history)),
                        count);

        break;
    }

    case static_cast<std::uint32_t>(msg::EnterAccepted): {
        const message_enter_accepted *accepted =
            static_cast<const message_enter_accepted *>(data);

        session_data.enter_accepted = true;
        session_data.spawn_scene = accepted->scene;
        session_data.current_stage = stage::Playing;
        session_data.shown = {};
        session_data.dialog_active = false;
        session_data.dialog_voice = false;
        session_data.dialog_bot = false;
        session_data.wait_reason = accept_wait::None;
        session_data.wait_player = 0;
        session_data.wait_missing = 0;
        session_data.wait_status_received = false;

        engine::core::log_info(
            engine::i18n::key::logLoadingFinished,
            static_cast<unsigned long long>(session_data.players.size()));

        break;
    }

    case static_cast<std::uint32_t>(msg::WaitStatus): {
        const message_wait_status *status =
            static_cast<const message_wait_status *>(data);

        if (status->reason >
            static_cast<std::uint32_t>(accept_wait::VoicePrint)) {
            return;
        }

        session_data.wait_reason = static_cast<accept_wait>(status->reason);
        session_data.wait_player = status->player;
        session_data.wait_missing = status->missing;
        session_data.wait_status_received = true;
        break;
    }

    case static_cast<std::uint32_t>(msg::AdminResult): {
        const message_admin_result *result =
            static_cast<const message_admin_result *>(data);

        session_data.admin_logged = result->ok != 0;
        break;
    }

    case static_cast<std::uint32_t>(msg::Kicked): {
        set_error(session_data, engine::i18n::key::netKicked);
        break;
    }

    case static_cast<std::uint32_t>(msg::Ping): {
        client_send(session_data, msg::Pong, data, sizeof(message_ping));
        break;
    }

    case static_cast<std::uint32_t>(msg::GlobalMusic): {
        const message_global_music &music =
            *static_cast<const message_global_music *>(data);

        apply_global_music(session_data, music.index);
        break;
    }

    case static_cast<std::uint32_t>(msg::BotList): {
        handle_bot_list(session_data,
                        *static_cast<const message_bot_list *>(data));

        break;
    }

    case static_cast<std::uint32_t>(msg::BotState): {
        handle_bot_state(session_data,
                         *static_cast<const message_bot_state *>(data));

        break;
    }

    case static_cast<std::uint32_t>(msg::BotEntry): {
        handle_bot_entry(session_data,
                         *static_cast<const message_bot_entry *>(data));

        break;
    }

    case static_cast<std::uint32_t>(msg::BotResult): {
        handle_bot_result(session_data,
                          *static_cast<const message_bot_result *>(data));

        break;
    }

    default:
        break;
    }
}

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

} // namespace

void client_send(session &session_data, msg type, const void *data,
                 std::size_t size) {
    if (!session_data.client) {
        return;
    }

    session_data.client->send(1, static_cast<std::uint32_t>(type), data, size,
                              0);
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
              job->path.c_str(), job->kind, job->owner);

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
            receive(*session_data.server_state, peer, type, data, size);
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
                  MANO_PROJECT_VERSION);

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

} // namespace mano::game::net
