#include "manotete/game/net/session_resources.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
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
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_resources::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_resources::session_resources(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_resources::~session_resources() = default;

namespace {
constexpr std::size_t sync_chunks_per_frame = 24;
constexpr std::size_t offer_in_flight = 4;
constexpr std::size_t offers_per_frame = 8;
} // namespace

void session_resources::send_bulk(msg type, const void *data,
                                  std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.client_send_on(type, data, size, 1);
}

void session_resources::send_offer(const offer_job &job) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_upload_offer offer{};
    std::memcpy(offer.hash.data(), job.hash.data(), hash_size);
    offer.size = job.size;
    offer.owner = job.owner;
    offer.kind = static_cast<std::uint8_t>(job.kind);
    wire_copy(offer.rel, job.rel);
    session_.client_send(msg::UploadOffer, &offer, sizeof(offer));
    ++ctx.offers_sent;
}

void session_resources::offer_character_data(
    const data::character &character_data, std::uint32_t owner) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (const manifest_file &file : character_manifest(character_data)) {
        session_.queue_offer(file.rel, file.kind, owner);
    }
}

void session_resources::offer_character() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.character_offered || !ctx.claim_requested || !ctx.claim.has_local) {
        return;
    }

    const std::vector<data::character> &characters =
        ctx.game->data()->characters();

    if (ctx.claim.local_index >= characters.size()) {
        return;
    }

    session_.offer_character_data(characters.at(ctx.claim.local_index),
                                  ctx.claim.resource_owner);

    ctx.character_offered = true;
}

/// Publishes every character the room can play, not just this player's.
/// @throws std::bad_alloc when allocating state or buffers.
void session_resources::offer_prepared() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.host || ctx.prepared_offered ||
        !(ctx.host_roles || ctx.game->lobby().state().host_roles)) {
        return;
    }

    const std::vector<data::character> &characters =
        ctx.game->data()->characters();

    for (const core::host_role &prepared :
         ctx.game->lobby().state().prepared_roles) {
        for (const data::character &character_data : characters) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            session_.offer_character_data(character_data, ctx.room->self_id);

            break;
        }
    }

    ctx.prepared_offered = true;
}

void session_resources::offer_map() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.map_offered || !ctx.host ||
        ctx.map_index >= ctx.game->data()->maps().size()) {
        return;
    }

    const data::map &map_data = ctx.game->data()->maps().at(ctx.map_index);

    for (const manifest_file &file : room_manifest(map_data)) {
        session_.queue_offer(file.rel, file.kind, 0);
    }

    ctx.map_offered = true;
}

namespace {
/// The queue admission both offer entry points share: a job is only worth
/// hashing once this client has an id and the file has a path.
/// @param rel Relative path inside the package tree.
/// @param path Game-form path using forward slashes.
/// @param kind Category discriminator selecting the handled case.
/// @param owner Count or index used by owner.
/// @throws std::bad_alloc when allocating state or buffers.
} // namespace

void session_resources::enqueue_offer(std::string_view rel, std::string path,
                                      resource_kind kind, std::uint32_t owner) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (rel.empty() || path.empty() || ctx.room->self_id == 0) {
        return;
    }

    offer_job job;
    job.path = std::move(path);
    job.kind = kind;
    job.owner = owner;
    job.rel.assign(rel);
    ctx.offer_queue.push_back(std::move(job));
    ctx.manifest_sent = false;
}

void session_resources::queue_offer(std::string_view rel, resource_kind kind,
                                    std::uint32_t owner) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (rel.empty() || ctx.room->self_id == 0) {
        return;
    }

    // The core state still names files by owning string, so the view is
    // materialized for that call alone.
    std::string path = ctx.game->absolute_path(std::string(rel));
    session_.enqueue_offer(rel, std::move(path), kind, owner);
}

void session_resources::queue_offer_path(std::string_view rel,
                                         std::string_view path,
                                         resource_kind kind,
                                         std::uint32_t owner) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.enqueue_offer(rel, std::string(path), kind, owner);
}

[[nodiscard]] std::string_view
session_resources::resource_path(std::uint32_t owner,
                                 std::string_view rel) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    static constexpr std::string_view empty;

    if (rel.empty()) {
        return empty;
    }

    const resource_entry *entry = ctx.resources->find_rel(owner, rel);

    return entry != nullptr && entry->available ? std::string_view{entry->path}
                                                : empty;
}

namespace {
/// Pops one finished hashing job; empty when none is ready.
/// @return The requested value, or nullopt when none is available.
} // namespace

[[nodiscard]] std::optional<std::shared_ptr<offer_job>>
session_resources::pop_done_job() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::scoped_lock lock(ctx.offer_mutex);

    if (ctx.offer_done.empty()) {
        return {};
    }

    auto job = std::move(ctx.offer_done.front());
    ctx.offer_done.pop_front();
    return job;
}

void session_resources::collect_offer(const std::shared_ptr<offer_job> &job) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (std::size_t index = 0; index < ctx.offer_running.size(); ++index) {
        if (ctx.offer_running.at(index) == job) {
            ctx.offer_running.erase(ctx.offer_running.begin() +
                                    static_cast<long>(index));

            break;
        }
    }

    if (job->ok) {
        owned_resource *owned =
            session_.owned_add(std::as_bytes(std::span(job->hash)), job->rel,
                               job->path, job->kind, job->owner);

        if (owned != nullptr) {
            session_.send_offer(*job);
        }
    } else if (!job->rel.empty()) {
        engine::core::log_warning(engine::i18n::key::logResourceUnsyncable,
                                  job->rel.c_str());
    }
}

void session_resources::pump_offers() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.manifest_started) {
        return;
    }

    for (std::size_t index = 0; index < offers_per_frame; ++index) {
        const std::optional<std::shared_ptr<offer_job>> job =
            session_.pop_done_job();

        if (!job.has_value()) {
            break;
        }

        session_.collect_offer(*job);
    }

    while (!ctx.offer_queue.empty() &&
           ctx.offer_running.size() < offer_in_flight) {
        offer_job pending = std::move(ctx.offer_queue.front());
        ctx.offer_queue.pop_front();

        auto owned_job = std::make_shared<offer_job>(std::move(pending));
        offer_job *raw = owned_job.get();
        auto *session_ptr = &ctx;

        const bool submitted = ctx.hashes->submit({
            .work =
                [session_ptr, raw, owned_job]() mutable {
                    // The room waits for every offered file, so a throw here
                    // would strand the job in `offer_running` and the manifest
                    // would never be closed; the failure is reported as an
                    // unsyncable file.
                    try {
                        const auto size =
                            engine::platform::file::file_io::size(raw->path);

                        raw->ok = size.has_value() && *size > 0 &&
                                  *size <= max_offer_bytes;

                        if (raw->ok) {
                            raw->size = static_cast<std::uint32_t>(*size);

                            const engine::core::sha256_digest hash =
                                engine::core::sha256::sha256_file(raw->path);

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
            ctx.offer_running.push_back(std::move(owned_job));
        }
    }

    if (!ctx.manifest_sent && ctx.offer_queue.empty() &&
        ctx.offer_running.empty()) {
        message_upload_end end{};
        end.count = ctx.offers_sent;
        session_.client_send(msg::UploadEnd, &end, sizeof(end));
        ctx.manifest_sent = true;
    }
}

void session_resources::queue_manifest() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.manifest_started) {
        ctx.manifest_started = true;
        ctx.offers_sent = 0;
    }

    ctx.manifest_sent = false;

    session_.offer_prepared();
    session_.offer_character();
    session_.offer_map();
}

void session_resources::send_upload_chunks() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.upload_data.empty() || !ctx.client) {
        return;
    }

    const auto upload_size = static_cast<std::uint32_t>(ctx.upload_data.size());

    alignas(message_resource_part)
        std::array<std::uint8_t, sizeof(message_resource_part) + chunk_size>
            buffer{};

    for (std::size_t sent = 0; sent < sync_chunks_per_frame; ++sent) {
        const std::uint32_t offset =
            ctx.upload_index * static_cast<std::uint32_t>(chunk_size);

        if (offset >= upload_size) {
            break;
        }

        const resource_part_span span = frame_resource_part(
            buffer.data(), std::as_bytes(std::span(ctx.upload_hash)),
            {
                .chunk_index = ctx.upload_index,
                .chunk_count = ctx.upload_chunk_count,
                .total_size = upload_size,
            });

        const std::span<std::uint8_t> bytes{buffer};
        const std::span<const std::uint8_t> source{ctx.upload_data};

        std::memcpy(
            bytes.subspan(sizeof(message_resource_part), span.bytes).data(),
            source.subspan(offset, span.bytes).data(), span.bytes);

        session_.send_bulk(msg::ResourcePart, buffer.data(),
                           sizeof(message_resource_part) + span.bytes);

        ctx.speed_sent_bytes += span.bytes;

        ++ctx.upload_index;
    }

    if (ctx.upload_index >= ctx.upload_chunk_count) {
        const std::uint32_t empty = 0;
        session_.send_bulk(msg::UploadDone, &empty, sizeof(empty));
        ctx.upload_data.clear();
        ctx.upload_index = 0;
        ctx.upload_chunk_count = 0;
    }
}
} // namespace manotete::game::net
