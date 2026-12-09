#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_messages_internal.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
namespace {

/** Takes one catalogued resource into the local store. A file this machine
    provides is always read from its own directory, never from a cached copy of
    the same bytes: the voice work counts prepared samples by path, so a second
    path for one sample would clone that sample twice. */
void resolve_catalog_entry(session &session_data,
                           const message_catalog_entry &entry) {
    if (entry.kind > static_cast<std::uint8_t>(resource_kind::ScriptVoice)) {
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

/** Resolves one script asset the room catalogued; empty when it did not arrive
    yet, in which case the line simply draws without it. */
std::string script_asset_path(const session &session_data,
                              std::string_view rel) {
    if (rel.empty()) {
        return {};
    }

    if (const resource_entry *entry = session_data.resources->find_rel(0, rel);
        entry != nullptr && entry->available) {
        return entry->path;
    }

    return {};
}

/** Turns one broadcast script line into the staged line the play screen draws,
    resolving every relative file against the room catalog. */
play::script_line staged_script_line(const session &session_data,
                                     const message_script_line &message) {
    play::script_line line;

    line.background = script_asset_path(
        session_data, wire_text(message.background, rel_capacity));

    line.name = std::string(wire_text(message.name, name_capacity));
    line.color = {message.color[0], message.color[1], message.color[2]};
    line.text = std::string(wire_text(message.text, chat_capacity));
    line.line = message.line;
    line.total_lines = message.total_lines;
    line.utterance = message.utterance;
    line.voiced = message.voiced != 0;
    line.preset_voiced = message.preset_voiced != 0;

    const std::uint32_t actors = std::min<std::uint32_t>(
        message.actor_count, static_cast<std::uint32_t>(max_script_actors));

    for (std::uint32_t index = 0; index < actors; ++index) {
        const message_script_actor &source = message.actors[index];

        play::script_actor actor;

        actor.sprite = script_asset_path(
            session_data, wire_text(source.sprite, rel_capacity));

        actor.position = source.position;
        actor.humanoid = source.humanoid != 0;

        line.actors.push_back(std::move(actor));
    }

    return line;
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

} // namespace

void handle_room_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size) {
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

    case static_cast<std::uint32_t>(msg::ScriptState): {
        const message_script_state &status =
            *static_cast<const message_script_state *>(data);

        if (status.active == 0) {
            play::apply_script_state(session_data, false, std::string_view{},
                                     0);
        } else {
            play::apply_script_state(session_data, true,
                                     wire_text(status.name, name_capacity),
                                     status.total_lines);
        }

        break;
    }

    case static_cast<std::uint32_t>(msg::ScriptLine): {
        play::apply_script_line(
            session_data,
            staged_script_line(
                session_data, *static_cast<const message_script_line *>(data)));

        break;
    }

    case static_cast<std::uint32_t>(msg::GlobalMusic): {
        const message_global_music &music =
            *static_cast<const message_global_music *>(data);

        apply_global_music(session_data, music.index);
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

} // namespace manotete::game::net
