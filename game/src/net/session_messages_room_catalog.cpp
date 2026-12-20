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
#include "manotete/game/net/session_room_routes.h"

namespace manotete::game::net {
namespace {
/// Takes one catalogued resource into the local store. A file this machine
/// provides is always read from its own directory, never from a cached copy of
/// the same bytes: the voice work counts prepared samples by path, so a second
/// path for one sample would clone that sample twice.
void resolve_catalog_entry(session &session_data,
                           const message_catalog_entry &entry) {
    if (entry.kind > static_cast<std::uint8_t>(resource_kind::ScriptVoice)) {
        engine::core::log_warning(engine::i18n::key::logCatalogKind,
                                  static_cast<unsigned long long>(entry.kind));

        return;
    }

    const std::optional<int> index = session_data.resources->add(
        std::as_bytes(std::span(entry.hash)), entry.size,
        static_cast<resource_kind>(entry.kind), entry.owner,
        wire_text(entry.rel));

    if (!index.has_value()) {
        return;
    }

    resource_entry *resource =
        session_data.resources->at(static_cast<std::size_t>(*index));

    if (resource == nullptr) {
        return;
    }

    // Only a resource the room's server already holds may be requested; the
    // rest can only be uploaded first, and asking for them would just be
    // ignored. A later readiness notice flips this on.
    resource->fetchable = entry.available != 0;

    const bool provided_here =
        entry.owner == self_resource_owner(session_data) ||
        (session_data.host && entry.owner == 0);

    if (provided_here) {
        const owned_resource *owned =
            owned_find_rel(session_data, resource->rel);

        if (owned != nullptr &&
            hash_equals(std::as_bytes(std::span(owned->hash)),
                        std::as_bytes(std::span(entry.hash)))) {
            session_data.resources->set_path(*index, owned->path);
        }
    }

    // A manual import of the same content already sits in this machine's
    // library, so the room reads that file instead of downloading a copy.
    if (!resource->available && session_data.library != nullptr &&
        session_data.library->ready()) {
        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), resource->hash.data(), digest.size());

        const std::string path = session_data.library->find(digest);

        if (!path.empty()) {
            session_data.resources->set_path(*index, path);
        }
    }

    if (session_data.thumbnail_path.empty() &&
        session_data.has_thumbnail_hash &&
        hash_equals(std::as_bytes(std::span(entry.hash)),
                    std::as_bytes(std::span(session_data.thumbnail_hash))) &&
        resource->available) {
        session_data.thumbnail_path = resource->path;
    }
}

/// Resolves a ResourcePart's hash to the store entry that still needs those
/// bytes. Identical content may be catalogued under more than one owner or
/// name, and two names with different extensions resolve to different cache
/// files, so a copy can still be missing after another one finished; the
/// transfer goes to the copy already receiving it, or else to the first copy
/// that is still missing. Returns nothing when every copy is present.
std::optional<int> chunk_target(const session &session_data,
                                engine::core::const_byte_span hash) {
    std::optional<int> missing;

    const std::span<const resource_entry> catalog =
        session_data.resources->entries();

    for (std::size_t index = 0; index < catalog.size(); ++index) {
        const resource_entry &entry = catalog.subspan(index, 1).front();

        if (!hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            continue;
        }

        if (session_data.resources->downloading(static_cast<int>(index))) {
            return static_cast<int>(index);
        }

        if (!entry.available && !missing.has_value()) {
            missing = static_cast<int>(index);
        }
    }

    return missing;
}

/// Takes the rows of one batched catalog packet. The room ships its catalog as
/// runs of these, so the burst a join used to make — one reliable message per
/// row — collapses into a handful, while each row still resolves on its own.
void apply_catalog_batch(session &session_data, const void *data,
                         std::size_t size) {
    std::vector<message_catalog_entry> batch;

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!decode_catalog_batch(bytes, batch)) {
        return;
    }

    for (const message_catalog_entry &entry : batch) {
        resolve_catalog_entry(session_data, entry);
    }

    if (!batch.empty()) {
        session_data.catalog_state_dirty = true;
    }
}

void apply_catalog_end(session &session_data, [[maybe_unused]] const void *data,
                       [[maybe_unused]] std::size_t size) {
    session_data.catalog_complete = true;
}

void apply_catalog_remove(session &session_data,
                          const message_catalog_remove &remove) {
    session_data.resources->remove_owner(remove.owner);
    session_data.catalog_state_dirty = true;
}

void apply_upload_request(session &session_data,
                          const message_upload_request &request) {
    if (!session_data.upload_data.empty() || session_data.upload_loading) {
        return;
    }

    const owned_resource *owned =
        owned_find_hash(session_data, std::as_bytes(std::span(request.hash)));

    if (owned == nullptr) {
        return;
    }

    auto job = std::make_shared<upload_job>();

    job->rel = owned->rel;
    job->path = owned->path;
    job->kind = owned->kind;
    job->owner = owned->owner;
    job->requested = request.hash;

    session *owner = &session_data;
    session_data.upload_loading = true;

    // The file is read and re-hashed away from the frame loop: the room
    // gets its answer only after the bytes proved they still are what was
    // offered. Nothing may escape the worker thread, so a failed read or hash
    // still files the job, marked unread, instead of stranding the request.
    const bool submitted = session_data.hashes->submit({
        .work =
            [owner, job] {
                try {
                    job->data = engine::platform::file::read(job->path);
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
        session_data.upload_loading = false;
    }
}

void apply_upload_done(session &session_data, [[maybe_unused]] const void *data,
                       [[maybe_unused]] std::size_t size) {
    session_data.uploads_done = true;
}

void apply_resource_ready(session &session_data,
                          const message_resource_ready &ready) {
    const std::optional<int> index =
        session_data.resources->find_hash(std::as_bytes(std::span(ready.hash)));

    if (index.has_value()) {
        session_data.resources->at(static_cast<std::size_t>(*index))
            ->fetchable = true;
    }
}

/// The chunk's bytes travel after the fixed header, so the body length must
/// have been read as a separate span: a packet shorter than the header carries
/// no chunk fields at all, and the payload length must equal the byte count the
/// sender wrote.
void apply_resource_part(session &session_data,
                         const message_resource_part &part,
                         const std::uint8_t *body, std::size_t body_size) {
    if (body_size != part.bytes) {
        return;
    }

    const std::optional<int> index =
        chunk_target(session_data, std::as_bytes(std::span(part.hash)));

    if (!index.has_value()) {
        return;
    }

    resource_entry *entry =
        session_data.resources->at(static_cast<std::size_t>(*index));

    if (entry == nullptr || entry->available) {
        return;
    }

    bool completed = false;

    const bool accepted = session_data.resources->receive_chunk(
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

        session_data.resources->reset_download(*index);

        return;
    }

    session_data.speed_received_bytes += body_size;

    if (completed) {
        session_data.resources->refresh();

        if (session_data.has_thumbnail_hash &&
            session_data.thumbnail_path.empty() &&
            hash_equals(
                std::as_bytes(std::span(part.hash)),
                std::as_bytes(std::span(session_data.thumbnail_hash)))) {
            session_data.thumbnail_path = entry->path;
        }
    }
}

/// The catalog, upload and resource messages this client applies, keyed by wire
/// value; the room dispatch asks this table first and keeps looking when the
/// type belongs to another group.
constexpr std::array<room_route, 7> catalog_routes = {
    {
        {
            .type = msg::CatalogEntry,
            .handler = apply_catalog_batch,
        },
        {.type = msg::CatalogEnd, .handler = apply_catalog_end},
        {
            .type = msg::CatalogRemove,
            .handler =
                room_trampoline<message_catalog_remove, apply_catalog_remove>,
        },
        {
            .type = msg::UploadRequest,
            .handler =
                room_trampoline<message_upload_request, apply_upload_request>,
        },
        {.type = msg::UploadDone, .handler = apply_upload_done},
        {
            .type = msg::ResourceReady,
            .handler =
                room_trampoline<message_resource_ready, apply_resource_ready>,
        },
        {
            .type = msg::ResourcePart,
            .handler =
                room_trampoline<message_resource_part, apply_resource_part>,
        },
    },
};
} // namespace

bool handle_catalog_room_message(session &session_data, std::uint32_t type,
                                 const void *data, std::size_t size) {
    for (const room_route &route : catalog_routes) {
        if (static_cast<std::uint32_t>(route.type) != type) {
            continue;
        }

        route.handler(session_data, data, size);

        return true;
    }

    return false;
}
} // namespace manotete::game::net
