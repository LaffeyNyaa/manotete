#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_messages_internal.h"

namespace manotete::game::net {
namespace {
constexpr std::size_t sync_chunks_per_frame = 24;
constexpr std::size_t offer_in_flight = 4;
constexpr std::size_t offers_per_frame = 8;

void send_bulk(session &session_data, msg type, const void *data,
               std::size_t size) {
    client_send_on(session_data, type, data, size, 1);
}

void send_offer(session &session_data, const offer_job &job) {
    message_upload_offer offer{};
    std::memcpy(offer.hash.data(), job.hash.data(), hash_size);
    offer.size = job.size;
    offer.owner = job.owner;
    offer.kind = static_cast<std::uint8_t>(job.kind);
    wire_copy(offer.rel, job.rel);
    client_send(session_data, msg::UploadOffer, &offer, sizeof(offer));
    ++session_data.offers_sent;
}

void offer_character_data(session &session_data,
                          const data::character &character_data,
                          std::uint32_t owner) {
    queue_offer(session_data,
                std::format("characters/{}/character.json", character_data.id),
                resource_kind::CharacterJson, owner);

    for (const data::expression &expression_data : character_data.expressions) {
        queue_offer(session_data, expression_data.sprite,
                    resource_kind::CharacterSprite, owner);
    }

    if (!character_data.voice.empty()) {
        queue_offer(session_data, character_data.voice,
                    resource_kind::CharacterVoice, owner);
    }

    for (const data::preset &preset_data : character_data.presets) {
        if (!preset_data.voice.empty()) {
            queue_offer(session_data, preset_data.voice,
                        resource_kind::CharacterPresetVoice, owner);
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
                         characters.at(session_data.claim.local_index),
                         session_data.claim.resource_owner);

    session_data.character_offered = true;
}

/// Publishes every character the room can play, not just this player's.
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
        session_data.game->data->maps().at(session_data.map_index);

    queue_offer(session_data, std::format("maps/{}/map.json", map_data.id),
                resource_kind::MapJson, 0);

    if (!map_data.thumbnail.empty()) {
        queue_offer(session_data, map_data.thumbnail,
                    resource_kind::MapThumbnail, 0);
    }

    for (const data::scene &scene_data : map_data.scenes) {
        if (!scene_data.image.empty()) {
            queue_offer(session_data, scene_data.image, resource_kind::MapScene,
                        0);
        }
    }

    for (const data::music_track &music : map_data.musics) {
        if (!music.rel.empty()) {
            queue_offer(session_data, music.rel, resource_kind::MapMusic, 0);
        }
    }

    session_data.map_offered = true;
}
} // namespace

void queue_offer(session &session_data, std::string_view rel,
                 resource_kind kind, std::uint32_t owner) {
    if (rel.empty() || session_data.self_id == 0) {
        return;
    }

    offer_job job;

    // The core state still names files by owning string, so the view is
    // materialized for that call alone.
    job.path = absolute_path(*session_data.game, std::string(rel));

    if (job.path.empty()) {
        return;
    }

    job.kind = kind;
    job.owner = owner;
    job.rel.assign(rel);
    session_data.offer_queue.push_back(std::move(job));
    session_data.manifest_sent = false;
}

std::string_view resource_path(const session &session_data, std::uint32_t owner,
                               std::string_view rel) {
    static constexpr std::string_view empty;

    if (rel.empty()) {
        return empty;
    }

    const resource_entry *entry = session_data.resources->find_rel(owner, rel);

    return entry != nullptr && entry->available ? std::string_view{entry->path}
                                                : empty;
}

namespace {
/// Pops one finished hashing job; empty when none is ready.
std::optional<std::shared_ptr<offer_job>> pop_done_job(session &session_data) {
    std::scoped_lock lock(session_data.offer_mutex);

    if (session_data.offer_done.empty()) {
        return {};
    }

    auto job = std::move(session_data.offer_done.front());
    session_data.offer_done.pop_front();
    return job;
}

void collect_offer(session &session_data,
                   const std::shared_ptr<offer_job> &job) {
    for (std::size_t index = 0; index < session_data.offer_running.size();
         ++index) {
        if (session_data.offer_running.at(index) == job) {
            session_data.offer_running.erase(
                session_data.offer_running.begin() + static_cast<long>(index));

            break;
        }
    }

    if (job->ok) {
        owned_resource *owned =
            owned_add(session_data, std::as_bytes(std::span(job->hash)),
                      job->rel, job->path, job->kind, job->owner);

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

    for (std::size_t index = 0; index < offers_per_frame; ++index) {
        const std::optional<std::shared_ptr<offer_job>> job =
            pop_done_job(session_data);

        if (!job.has_value()) {
            break;
        }

        collect_offer(session_data, *job);
    }

    while (!session_data.offer_queue.empty() &&
           session_data.offer_running.size() < offer_in_flight) {
        offer_job pending = std::move(session_data.offer_queue.front());
        session_data.offer_queue.pop_front();

        auto owned_job = std::make_shared<offer_job>(std::move(pending));
        offer_job *raw = owned_job.get();
        auto *session_ptr = &session_data;

        const bool submitted = session_data.hashes->submit({
            .work =
                [session_ptr, raw, owned_job]() mutable {
                    // The room waits for every offered file, so a throw here
                    // would strand the job in `offer_running` and the manifest
                    // would never be closed; the failure is reported as an
                    // unsyncable file.
                    try {
                        const auto size =
                            engine::platform::file::size(raw->path);

                        raw->ok = size.has_value() && *size > 0 &&
                                  *size <= max_offer_bytes;

                        if (raw->ok) {
                            raw->size = static_cast<std::uint32_t>(*size);

                            const engine::core::sha256_digest hash =
                                engine::core::sha256_file(raw->path);

                            std::memcpy(raw->hash.data(), hash.data(),
                                        hash_size);
                        }
                    } catch (const std::exception &) {
                        raw->ok = false;
                    }

                    const std::scoped_lock lock(session_ptr->offer_mutex);

                    session_ptr->offer_done.push_back(std::move(owned_job));
                },
            .discard = {},
        });

        if (submitted) {
            session_data.offer_running.push_back(std::move(owned_job));
        }
    }

    if (!session_data.manifest_sent && session_data.offer_queue.empty() &&
        session_data.offer_running.empty()) {
        message_upload_end end{};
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

void send_upload_chunks(session &session_data) {
    if (session_data.upload_data.empty() || !session_data.client) {
        return;
    }

    const auto upload_size =
        static_cast<std::uint32_t>(session_data.upload_data.size());

    alignas(message_resource_part)
        std::array<std::uint8_t, sizeof(message_resource_part) + chunk_size>
            buffer{};

    for (std::size_t sent = 0; sent < sync_chunks_per_frame; ++sent) {
        const std::uint32_t offset =
            session_data.upload_index * static_cast<std::uint32_t>(chunk_size);

        if (offset >= upload_size) {
            break;
        }

        const resource_part_span span = frame_resource_part(
            buffer.data(), std::as_bytes(std::span(session_data.upload_hash)),
            {
                .chunk_index = session_data.upload_index,
                .chunk_count = session_data.upload_chunk_count,
                .total_size = upload_size,
            });

        const std::span<std::uint8_t> bytes{buffer};
        const std::span<const std::uint8_t> source{session_data.upload_data};

        std::memcpy(
            bytes.subspan(sizeof(message_resource_part), span.bytes).data(),
            source.subspan(offset, span.bytes).data(), span.bytes);

        send_bulk(session_data, msg::ResourcePart, buffer.data(),
                  sizeof(message_resource_part) + span.bytes);

        session_data.speed_sent_bytes += span.bytes;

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
} // namespace manotete::game::net
