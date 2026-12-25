#include "manotete/game/net/session_messages_catalog.h"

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
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_messages_catalog::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_messages_catalog::session_messages_catalog(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_messages_catalog::~session_messages_catalog() = default;

namespace {} // namespace

void session_messages_catalog::resolve_catalog_entry(
    const message_catalog_entry &entry) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (entry.kind > static_cast<std::uint8_t>(resource_kind::ItemImage)) {
        engine::core::log_warning(engine::i18n::key::logCatalogKind,
                                  static_cast<unsigned long long>(entry.kind));

        return;
    }

    const std::optional<int> index =
        ctx.resources->add(std::as_bytes(std::span(entry.hash)), entry.size,
                           static_cast<resource_kind>(entry.kind), entry.owner,
                           wire_text(entry.rel));

    if (!index.has_value()) {
        return;
    }

    resource_entry *resource =
        ctx.resources->at(static_cast<std::size_t>(*index));

    if (resource == nullptr) {
        return;
    }

    // Only a resource the room's server already holds may be requested; the
    // rest can only be uploaded first, and asking for them would just be
    // ignored. A later readiness notice flips this on.
    resource->fetchable = entry.available != 0;

    const bool item_image =
        entry.kind == static_cast<std::uint8_t>(resource_kind::ItemImage);

    const bool provided_here = item_image ||
                               entry.owner == session_.self_resource_owner() ||
                               (ctx.host && entry.owner == 0);

    if (provided_here) {
        const owned_resource *owned = session_.owned_find_rel(resource->rel);

        if (owned != nullptr &&
            hash_equals(std::as_bytes(std::span(owned->hash)),
                        std::as_bytes(std::span(entry.hash)))) {
            ctx.resources->set_path(*index, owned->path);
        }
    }

    // A manual import of the same content already sits in this machine's
    // library, so the room reads that file instead of downloading a copy.
    if (!resource->available && ctx.library != nullptr &&
        ctx.library->ready()) {
        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), resource->hash.data(), digest.size());

        const std::string path = ctx.library->find(digest);

        if (!path.empty()) {
            ctx.resources->set_path(*index, path);
        }
    }

    if (ctx.thumbnail_path.empty() && ctx.has_thumbnail_hash &&
        hash_equals(std::as_bytes(std::span(entry.hash)),
                    std::as_bytes(std::span(ctx.thumbnail_hash))) &&
        resource->available) {
        ctx.thumbnail_path = resource->path;
    }
}

[[nodiscard]] std::optional<int> session_messages_catalog::chunk_target(
    engine::core::const_byte_span hash) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::optional<int> missing;

    const std::span<const resource_entry> catalog = ctx.resources->entries();

    for (std::size_t index = 0; index < catalog.size(); ++index) {
        const resource_entry &entry = catalog.subspan(index, 1).front();

        if (!hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            continue;
        }

        if (ctx.resources->downloading(static_cast<int>(index))) {
            return static_cast<int>(index);
        }

        if (!entry.available && !missing.has_value()) {
            missing = static_cast<int>(index);
        }
    }

    return missing;
}

void session_messages_catalog::apply_catalog_batch(const void *data,
                                                   std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<message_catalog_entry> batch;

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!protocol_wire::decode_catalog_batch(bytes, batch)) {
        return;
    }

    for (const message_catalog_entry &entry : batch) {
        session_.resolve_catalog_entry(entry);
    }

    if (!batch.empty()) {
        ctx.catalog_state_dirty = true;
    }
}

void session_messages_catalog::apply_catalog_end(
    [[maybe_unused]] const void *data, [[maybe_unused]] std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    ctx.catalog_complete = true;
}

void session_messages_catalog::apply_catalog_remove(
    const message_catalog_remove &remove) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.resources->remove_owner(remove.owner);
    ctx.catalog_state_dirty = true;
}

void session_messages_catalog::apply_upload_request(
    const message_upload_request &request) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.upload_data.empty() || ctx.upload_loading) {
        return;
    }

    const owned_resource *owned =
        session_.owned_find_hash(std::as_bytes(std::span(request.hash)));

    if (owned == nullptr) {
        return;
    }

    auto job = std::make_shared<upload_job>();

    job->rel = owned->rel;
    job->path = owned->path;
    job->kind = owned->kind;
    job->owner = owned->owner;
    job->requested = request.hash;

    session_context *owner = &ctx;
    ctx.upload_loading = true;

    // The file is read and re-hashed away from the frame loop: the room
    // gets its answer only after the bytes proved they still are what was
    // offered. Nothing may escape the worker thread, so a failed read or hash
    // still files the job, marked unread, instead of stranding the request.
    const bool submitted = ctx.hashes->submit({
        .work =
            [owner, job] {
                try {
                    job->data =
                        engine::platform::file::file_io::read(job->path);
                } catch (const std::exception &) {
                    job->data.clear();
                }

                job->read = !job->data.empty();

                if (job->read) {
                    try {
                        const engine::core::sha256_digest digest =
                            engine::core::sha256(job->data.data(),
                                                 job->data.size());

                        std::memcpy(job->digest.data(), digest.data(),
                                    hash_size);
                    } catch (const std::exception &) {
                        job->data.clear();
                        job->read = false;
                    }
                }

                try {
                    const std::scoped_lock lock(owner->upload_mutex);
                    owner->upload_done.push_back(job);
                } catch (...) {
                    // A queue that cannot allocate cannot be signalled back,
                    // and letting this escape would terminate the worker.
                    [[maybe_unused]] const std::exception_ptr ignored =
                        std::current_exception();
                }
            },
        .discard = {},
    });

    if (!submitted) {
        ctx.upload_loading = false;
    }
}

void session_messages_catalog::apply_upload_done(
    [[maybe_unused]] const void *data, [[maybe_unused]] std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    ctx.uploads_done = true;
}

void session_messages_catalog::apply_resource_ready(
    const message_resource_ready &ready) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::optional<int> index =
        ctx.resources->find_hash(std::as_bytes(std::span(ready.hash)));

    if (index.has_value()) {
        ctx.resources->at(static_cast<std::size_t>(*index))->fetchable = true;
    }
}

void session_messages_catalog::apply_resource_part(
    const message_resource_part &part, const std::uint8_t *body,
    std::size_t body_size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (body_size != part.bytes) {
        return;
    }

    const std::optional<int> index =
        session_.chunk_target(std::as_bytes(std::span(part.hash)));

    if (!index.has_value()) {
        return;
    }

    resource_entry *entry = ctx.resources->at(static_cast<std::size_t>(*index));

    if (entry == nullptr || entry->available) {
        return;
    }

    bool completed = false;

    const bool accepted = ctx.resources->receive_chunk(
        *index,
        {
            .chunk_index = part.chunk_index,
            .chunk_count = part.chunk_count,
            .total_size = part.total_size,
        },
        part.chunk_index * static_cast<std::uint32_t>(chunk_size),
        std::as_bytes(std::span(body, body_size)), &completed);

    if (!accepted) {
        engine::core::log_warning(engine::i18n::key::logResourceChunkRejected,
                                  entry->rel.c_str());

        ctx.resources->reset_download(*index);

        return;
    }

    ctx.speed_received_bytes += body_size;

    if (completed) {
        ctx.resources->refresh();

        if (ctx.has_thumbnail_hash && ctx.thumbnail_path.empty() &&
            hash_equals(std::as_bytes(std::span(part.hash)),
                        std::as_bytes(std::span(ctx.thumbnail_hash)))) {
            ctx.thumbnail_path = entry->path;
        }
    }
}

[[nodiscard]] bool session_messages_catalog::handle_catalog_room_message(
    std::uint32_t type, const void *data, std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (static_cast<msg>(type)) {
    case msg::CatalogEntry:
        session_.apply_catalog_batch(data, size);
        break;
    case msg::CatalogEnd:
        session_.apply_catalog_end(data, size);
        break;
    case msg::CatalogRemove:
        if (size >= sizeof(message_catalog_remove)) {
            session_.apply_catalog_remove(
                *static_cast<const message_catalog_remove *>(data));
        }

        break;
    case msg::UploadRequest:
        if (size >= sizeof(message_upload_request)) {
            session_.apply_upload_request(
                *static_cast<const message_upload_request *>(data));
        }

        break;
    case msg::UploadDone:
        session_.apply_upload_done(data, size);
        break;
    case msg::ResourceReady:
        if (size >= sizeof(message_resource_ready)) {
            session_.apply_resource_ready(
                *static_cast<const message_resource_ready *>(data));
        }

        break;
    case msg::ResourcePart:
        if (size >= sizeof(message_resource_part)) {
            const std::span<const std::uint8_t> packet(
                static_cast<const std::uint8_t *>(data), size);

            const std::span<const std::uint8_t> body =
                packet.subspan(sizeof(message_resource_part));

            session_.apply_resource_part(
                *static_cast<const message_resource_part *>(data), body.data(),
                body.size());
        }

        break;
    default:
        return false;
    }

    return true;
}
} // namespace manotete::game::net
