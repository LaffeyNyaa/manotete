#include <cstring>
#include <exception>
#include <format>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_messages_internal.h"

namespace manotete::game::net {
namespace {

constexpr std::size_t sync_chunks_per_frame = 24;
constexpr std::size_t offer_in_flight = 4;
constexpr std::size_t offers_per_frame = 8;

/** A ResourceNeed is repeated this quickly while nothing comes back: the
    server drops one it cannot start yet, and a single long timeout per
    resource would stall the whole sync for seconds at a time. */
constexpr std::uint64_t download_retry_ms = 300;

/** A need that received nothing for this long is reported once, so a transfer
    that never answers stays visible in the log without flooding it. */
constexpr std::uint64_t download_stall_warn_ms = 5000;

void send_bulk(session &session_data, msg type, const void *data,
               std::size_t size) {
    if (!session_data.client) {
        return;
    }

    session_data.client->send(1, static_cast<std::uint32_t>(type), data, size,
                              1);
}

void send_offer(session &session_data, const offer_job &job) {
    message_upload_offer offer;
    std::memset(&offer, 0, sizeof(offer));
    std::memcpy(offer.hash, job.hash.data(), hash_size);
    offer.size = job.size;
    offer.owner = job.owner;
    offer.kind = job.kind;
    wire_copy(offer.rel, sizeof(offer.rel), job.rel);
    client_send(session_data, msg::UploadOffer, &offer, sizeof(offer));
    ++session_data.offers_sent;
}

void offer_character_data(session &session_data,
                          const data::character &character_data,
                          std::uint32_t owner) {
    queue_offer(session_data,
                std::format("characters/{}/character.json", character_data.id),
                static_cast<std::uint8_t>(resource_kind::CharacterJson), owner);

    for (const data::expression &expression_data : character_data.expressions) {
        queue_offer(session_data, expression_data.sprite,
                    static_cast<std::uint8_t>(resource_kind::CharacterSprite),
                    owner);
    }

    if (!character_data.voice.empty()) {
        queue_offer(session_data, character_data.voice,
                    static_cast<std::uint8_t>(resource_kind::CharacterVoice),
                    owner);
    }

    for (const data::preset &preset_data : character_data.presets) {
        if (!preset_data.voice.empty()) {
            queue_offer(
                session_data, preset_data.voice,
                static_cast<std::uint8_t>(resource_kind::CharacterPresetVoice),
                owner);
        }
    }
}

void offer_character(session &session_data) {
    if (session_data.character_offered || !session_data.claim_requested ||
        !session_data.claim.has_local) {
        return;
    }

    const std::vector<data::character> &characters =
        session_data.game->data->characters();

    if (session_data.claim.local_index >= characters.size()) {
        return;
    }

    offer_character_data(session_data,
                         characters[session_data.claim.local_index],
                         session_data.claim.resource_owner);

    session_data.character_offered = true;
}

/** Publishes every character the room can play, not just this player's. */
void offer_prepared(session &session_data) {
    if (!session_data.host || session_data.prepared_offered ||
        !session_data.game->lobby.host_roles) {
        return;
    }

    const std::vector<data::character> &characters =
        session_data.game->data->characters();

    for (const core::host_role &prepared :
         session_data.game->lobby.prepared_roles) {
        for (const data::character &character_data : characters) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            offer_character_data(session_data, character_data,
                                 session_data.self_id);

            break;
        }
    }

    session_data.prepared_offered = true;
}

void offer_map(session &session_data) {
    if (session_data.map_offered || !session_data.host ||
        session_data.map_index >= session_data.game->data->maps().size()) {
        return;
    }

    const data::map &map_data =
        session_data.game->data->maps()[session_data.map_index];

    queue_offer(session_data, std::format("maps/{}/map.json", map_data.id),
                static_cast<std::uint8_t>(resource_kind::MapJson), 0);

    if (!map_data.thumbnail.empty()) {
        queue_offer(session_data, map_data.thumbnail,
                    static_cast<std::uint8_t>(resource_kind::MapThumbnail), 0);
    }

    for (const data::scene &scene_data : map_data.scenes) {
        if (!scene_data.image.empty()) {
            queue_offer(session_data, scene_data.image,
                        static_cast<std::uint8_t>(resource_kind::MapScene), 0);
        }
    }

    for (const data::music_track &music : map_data.musics) {
        if (!music.rel.empty()) {
            queue_offer(session_data, music.rel,
                        static_cast<std::uint8_t>(resource_kind::MapMusic), 0);
        }
    }

    session_data.map_offered = true;
}

/** Whether a resource is needed before the player has picked a role. */
bool is_preview_resource(const session &session_data,
                         const resource_entry &entry) {
    if (entry.kind == static_cast<std::uint8_t>(resource_kind::MapThumbnail)) {
        return true;
    }

    if (entry.kind !=
        static_cast<std::uint8_t>(resource_kind::CharacterSprite)) {
        return false;
    }

    for (const playable_role &role : session_data.role_catalog) {
        if (role.has_preview_hash &&
            hash_equals(entry.hash.data(), role.preview_hash.data())) {
            return true;
        }
    }

    return false;
}

} // namespace

void queue_offer(session &session_data, const std::string &rel,
                 std::uint8_t kind, std::uint32_t owner) {
    if (rel.empty() || session_data.self_id == 0) {
        return;
    }

    offer_job job;
    job.path = absolute_path(*session_data.game, rel);

    if (job.path.empty()) {
        return;
    }

    job.kind = kind;
    job.owner = owner;
    job.rel = rel;
    session_data.offer_queue.push_back(std::move(job));
    session_data.manifest_sent = false;
}

const char *resource_path(const session &session_data, std::uint32_t owner,
                          const std::string &rel) {
    static const char empty[] = "";

    if (rel.empty()) {
        return empty;
    }

    const resource_entry *entry = session_data.resources->find_rel(owner, rel);
    return entry != nullptr && entry->available ? entry->path.c_str() : empty;
}

namespace {

/** Pops one finished hashing job; returns false when none is ready. */
bool pop_done_job(session &session_data, std::shared_ptr<offer_job> *out) {
    std::lock_guard<std::mutex> lock(session_data.offer_mutex);

    if (session_data.offer_done.empty()) {
        return false;
    }

    *out = std::move(session_data.offer_done.front());
    session_data.offer_done.pop_front();
    return true;
}

void collect_offer(session &session_data, std::shared_ptr<offer_job> job) {
    for (std::size_t index = 0; index < session_data.offer_running.size();
         ++index) {
        if (session_data.offer_running[index] == job) {
            session_data.offer_running.erase(
                session_data.offer_running.begin() + static_cast<long>(index));

            break;
        }
    }

    if (job->ok) {
        owned_resource *owned =
            owned_add(session_data, job->hash.data(), job->rel.c_str(),
                      job->path.c_str(), job->kind, job->owner);

        if (owned != nullptr) {
            send_offer(session_data, *job);
        }
    } else if (!job->rel.empty()) {
        engine::core::log_warning(engine::i18n::key::logResourceUnsyncable,
                                  job->rel.c_str());
    }
}

} // namespace

void pump_offers(session &session_data) {
    if (!session_data.manifest_started) {
        return;
    }

    std::shared_ptr<offer_job> job;

    for (std::size_t index = 0;
         index < offers_per_frame && pop_done_job(session_data, &job);
         ++index) {
        collect_offer(session_data, std::move(job));
    }

    while (!session_data.offer_queue.empty() &&
           session_data.offer_running.size() < offer_in_flight) {
        offer_job pending = std::move(session_data.offer_queue.front());
        session_data.offer_queue.erase(session_data.offer_queue.begin());

        auto owned_job = std::make_shared<offer_job>(std::move(pending));
        offer_job *raw = owned_job.get();
        auto *session_ptr = &session_data;

        const bool submitted = session_data.hashes->submit([session_ptr, raw,
                                                            owned_job]() {
            /** The room waits for every offered file, so a throw here would
                strand the job in `offer_running` and the manifest would never
                be closed; the failure is reported as an unsyncable file. */
            try {
                const auto size = engine::platform::file::size(raw->path);

                raw->ok =
                    size.has_value() && *size > 0 && *size <= max_offer_bytes;

                if (raw->ok) {
                    raw->size = static_cast<std::uint32_t>(*size);

                    const engine::core::sha256_digest hash =
                        engine::core::sha256_file(raw->path);

                    std::memcpy(raw->hash.data(), hash.data(), hash_size);
                }
            } catch (const std::exception &) {
                raw->ok = false;
            }

            const std::lock_guard<std::mutex> lock(session_ptr->offer_mutex);
            session_ptr->offer_done.push_back(std::move(owned_job));
        });

        if (submitted) {
            session_data.offer_running.push_back(std::move(owned_job));
        }
    }

    if (!session_data.manifest_sent && session_data.offer_queue.empty() &&
        session_data.offer_running.empty()) {
        message_upload_end end;
        end.count = session_data.offers_sent;
        client_send(session_data, msg::UploadEnd, &end, sizeof(end));
        session_data.manifest_sent = true;
    }
}

void queue_manifest(session &session_data) {
    if (!session_data.manifest_started) {
        session_data.manifest_started = true;
        session_data.offers_sent = 0;
    }

    session_data.manifest_sent = false;

    offer_prepared(session_data);
    offer_character(session_data);
    offer_map(session_data);
}

bool session::request_role(const playable_role &role) {
    if (claim_requested || role.id.empty()) {
        return false;
    }

    if (claim_sent) {
        character_offered = false;
        manifest_started = false;
        manifest_sent = false;
        offers_sent = 0;
    }

    claim = role;
    claim_requested = true;
    try_send_claim(*this);

    return true;
}

bool session::request_observer() {
    if (claim_requested || observer_requested || claim_sent) {
        return false;
    }

    observer_requested = true;
    observer = true;
    try_send_claim(*this);

    return true;
}

void try_send_claim(session &session_data) {
    if (session_data.claim_sent || session_data.self_id == 0) {
        return;
    }

    if (!session_data.claim_requested && !session_data.observer_requested) {
        return;
    }

    if (session_data.claim.resource_owner == 0) {
        session_data.claim.resource_owner = session_data.self_id;
    }

    session_data.claim_sent = true;
    session_data.current_stage = stage::Loading;
    session_data.loading_step = loading_phase::Sync;

    message_claim claim{};

    if (!session_data.observer_requested) {
        claim = claim_of(session_data.claim);
    }

    client_send(session_data, msg::Enter, &claim, sizeof(claim));

    engine::core::log_info(
        engine::i18n::key::logRoleClaimed,
        static_cast<unsigned long long>(session_data.self_id),
        session_data.observer_requested ? "observer"
                                        : session_data.claim.id.c_str());

    queue_manifest(session_data);
}

void send_upload_chunks(session &session_data) {
    if (session_data.upload_data.empty() || !session_data.client) {
        return;
    }

    const std::uint32_t upload_size =
        static_cast<std::uint32_t>(session_data.upload_data.size());

    alignas(message_resource_part)
        std::uint8_t buffer[sizeof(message_resource_part) + chunk_size];

    for (std::size_t sent = 0; sent < sync_chunks_per_frame; ++sent) {
        const std::uint32_t offset =
            session_data.upload_index * static_cast<std::uint32_t>(chunk_size);

        if (offset >= upload_size) {
            break;
        }

        const std::uint32_t bytes = SDL_min(
            static_cast<std::uint32_t>(chunk_size), upload_size - offset);

        message_resource_part *part =
            reinterpret_cast<message_resource_part *>(buffer);

        std::memset(part, 0, sizeof(*part));
        std::memcpy(part->hash, session_data.upload_hash.data(), hash_size);
        part->chunk_index = session_data.upload_index;
        part->chunk_count = session_data.upload_chunk_count;
        part->total_size = upload_size;
        part->bytes = static_cast<std::uint16_t>(bytes);

        std::memcpy(buffer + sizeof(*part),
                    session_data.upload_data.data() + offset, bytes);

        send_bulk(session_data, msg::ResourcePart, buffer,
                  sizeof(*part) + bytes);

        session_data.speed_sent_bytes += bytes;

        ++session_data.upload_index;
    }

    if (session_data.upload_index >= session_data.upload_chunk_count) {
        const std::uint32_t empty = 0;
        send_bulk(session_data, msg::UploadDone, &empty, sizeof(empty));
        session_data.upload_data.clear();
        session_data.upload_index = 0;
        session_data.upload_chunk_count = 0;
    }
}

void resolve_library_entries(session &session_data) {
    if (session_data.library == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < session_data.resources->entries.size();
         ++index) {
        resource_entry &entry = session_data.resources->entries[index];

        if (entry.available) {
            continue;
        }

        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), entry.hash.data(), digest.size());

        /** A catalog entry was only waiting for the index; a match now makes
            the room read this machine's own file and skip the download. */
        const std::string path = session_data.library->find(digest);

        if (!path.empty()) {
            session_data.resources->set_path(static_cast<int>(index), path);
        }
    }

    if (session_data.thumbnail_path.empty() &&
        session_data.has_thumbnail_hash) {
        const int index = session_data.resources->find_hash(
            session_data.thumbnail_hash.data());

        if (index >= 0) {
            const resource_entry *entry =
                session_data.resources->at(static_cast<std::size_t>(index));

            if (entry != nullptr && entry->available) {
                session_data.thumbnail_path = entry->path;
            }
        }
    }
}

bool download_active(const session &session_data) {
    if (!session_data.pending_downloads.empty()) {
        return true;
    }

    for (std::size_t index = 0; index < session_data.resources->entries.size();
         ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            return true;
        }
    }

    return false;
}

int active_download_index(const session &session_data) {
    for (std::size_t index = 0; index < session_data.resources->entries.size();
         ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            return static_cast<int>(index);
        }
    }

    return -1;
}

namespace {

/** Whether this content already waits for an answer, so the start pass never
    asks for it twice. */
bool need_pending(const session &session_data,
                  const std::uint8_t hash[hash_size]) {
    for (const pending_download &pending : session_data.pending_downloads) {
        if (hash_equals(pending.hash.data(), hash)) {
            return true;
        }
    }

    return false;
}

/** Drops needs that can no longer be answered: the resource left the catalog,
    is already present, or its first chunk has arrived. */
void prune_pending_downloads(session &session_data) {
    std::vector<pending_download> &pending = session_data.pending_downloads;

    for (std::size_t index = 0; index < pending.size();) {
        const int entry_index =
            session_data.resources->find_hash(pending[index].hash.data());

        const resource_entry *entry =
            entry_index >= 0 ? session_data.resources->at(
                                   static_cast<std::size_t>(entry_index))
                             : nullptr;

        const bool answered = entry == nullptr || entry->available ||
                              session_data.resources->downloading(entry_index);

        if (answered) {
            pending.erase(pending.begin() + static_cast<long>(index));
            continue;
        }

        ++index;
    }
}

/** Repeats every need the server has not answered yet, and reports one that
    stays unanswered past the stall interval exactly once, so a broken transfer
    stays visible in the log without a line per retry. */
void retry_pending_downloads(session &session_data, std::uint64_t now) {
    for (pending_download &pending : session_data.pending_downloads) {
        if (now - pending.requested_ticks < download_retry_ms) {
            continue;
        }

        message_resource_need need;
        std::memcpy(need.hash, pending.hash.data(), hash_size);
        client_send(session_data, msg::ResourceNeed, &need, sizeof(need));
        pending.requested_ticks = now;

        if (pending.stall_warned ||
            now - pending.first_requested_ticks < download_stall_warn_ms) {
            continue;
        }

        pending.stall_warned = true;

        const int entry_index =
            session_data.resources->find_hash(pending.hash.data());

        if (entry_index < 0) {
            continue;
        }

        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(entry_index));

        if (entry != nullptr) {
            engine::core::log_warning(engine::i18n::key::logDownloadTimeout,
                                      entry->rel.c_str());
        }
    }
}

} // namespace

void request_downloads(session &session_data, bool preview_only) {
    if (!session_data.welcome_received || session_data.resources == nullptr) {
        return;
    }

    /** Nothing may be downloaded before the library index is complete, or a
        manual import and the download would race for the same resource. */
    if (session_data.library == nullptr || !session_data.library->ready()) {
        return;
    }

    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    prune_pending_downloads(session_data);
    retry_pending_downloads(session_data, now);

    std::size_t in_flight = session_data.pending_downloads.size();

    for (std::size_t index = 0; index < session_data.resources->entries.size();
         ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            ++in_flight;
        }
    }

    for (std::size_t index = 0;
         index < session_data.resources->entries.size() &&
         in_flight < static_cast<std::size_t>(max_parallel_transfers);
         ++index) {
        resource_entry &entry = session_data.resources->entries[index];

        /** A resource the server does not hold yet can only be uploaded, so
            asking for it would be ignored and waste a slot. */
        if (entry.available || !entry.fetchable ||
            session_data.resources->downloading(static_cast<int>(index))) {
            continue;
        }

        if (need_pending(session_data, entry.hash.data())) {
            continue;
        }

        /** A running cache check may prove this file is already present, so
            wait for its verdict instead of downloading a second copy. */
        if (session_data.resources->cache_check_pending(entry.hash.data(),
                                                        entry.rel)) {
            continue;
        }

        if (preview_only && !is_preview_resource(session_data, entry)) {
            continue;
        }

        pending_download pending;
        std::memcpy(pending.hash.data(), entry.hash.data(), hash_size);
        pending.requested_ticks = now;
        pending.first_requested_ticks = now;
        session_data.pending_downloads.push_back(pending);

        message_resource_need need;
        std::memcpy(need.hash, entry.hash.data(), hash_size);
        client_send(session_data, msg::ResourceNeed, &need, sizeof(need));

        ++in_flight;
    }
}

void report_catalog_state(session &session_data) {
    if (!session_data.catalog_complete || !session_data.client) {
        return;
    }

    const std::uint32_t missing = session_data.resources->missing_count();

    if (missing == session_data.last_reported_missing) {
        return;
    }

    message_catalog_state state;
    state.missing = missing;
    client_send(session_data, msg::CatalogState, &state, sizeof(state));
    session_data.last_reported_missing = missing;
}

} // namespace manotete::game::net
