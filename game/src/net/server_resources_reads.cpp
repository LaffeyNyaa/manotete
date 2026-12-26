#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_resource_read.h"

namespace manotete::game::net {
namespace {
/// How often one client's repeated request for a resource the room does not
/// hold yet may reach the log; the request itself is repeated every frame until
/// the transfer starts, so the warning must not follow that cadence.
constexpr std::uint64_t need_warn_interval_ms = 5000;
} // namespace

void server_state::warn_read_failed(std::string_view path) {
    const std::uint64_t now = SDL_GetTicks();

    if (now - read_warn_ticks() < need_warn_interval_ms) {
        return;
    }

    read_warn_ticks() = now;

    engine::core::log_warning(engine::i18n::key::logResourceReadFailed, path);
}

void server_state::queue_read_transfer(server_peer &peer,
                                       const resource_read &job) {
    const std::uint32_t size = job.size;
    const std::uint32_t chunks = chunk_count_of(size);

    if (chunks == 0 || chunks > max_transfer_chunks) {
        return;
    }

    const bool duplicate = std::ranges::any_of(
        peer.transfers, [&job](const server_transfer &transfer) {
            return hash_equals(std::as_bytes(std::span(transfer.hash)),
                               std::as_bytes(std::span(job.hash)));
        });

    if (duplicate) {
        return;
    }

    server_transfer transfer;
    transfer.hash = job.hash;
    transfer.path = job.path;
    transfer.size = size;
    transfer.chunk_count = chunks;

    peer.transfers.push_back(std::move(transfer));
}

void server_state::republish_resource(const resource_read &job) {
    const std::uint32_t size = job.size;

    std::size_t updated = 0;

    for (server_catalog_entry &entry : catalog()) {
        if (!hash_equals(std::as_bytes(std::span(entry.hash)),
                         std::as_bytes(std::span(job.hash)))) {
            continue;
        }

        // A snapshot archive stays the room's private input; republishing it
        // must not turn it into a catalog row clients receive.
        if (entry.kind ==
            static_cast<std::uint8_t>(resource_kind::ScriptSnapshot)) {
            continue;
        }

        entry.hash = job.actual;
        entry.size = size;
        ++updated;

        const server_resource *resource =
            resource_find(std::as_bytes(std::span(entry.hash)));

        const message_catalog_entry message =
            server_detail::catalog_message(entry, resource);

        broadcast_catalog_entries({&message, 1});
    }

    // Another answer already republished this file, so nothing is left to
    // correct and the warning stays one line.
    if (updated == 0) {
        return;
    }

    engine::core::log_warning(engine::i18n::key::logResourceChanged,
                              job.rel.c_str());

    // A peer still receiving the old digest, or still providing it, is dropped
    // back to the corrected catalog instead of finishing bytes the room can no
    // longer address.
    for (server_peer &peer : peers()) {
        std::erase_if(peer.transfers, [&job](const server_transfer &transfer) {
            return hash_equals(std::as_bytes(std::span(transfer.hash)),
                               std::as_bytes(std::span(job.hash)));
        });

        if (peer.uploading &&
            hash_equals(std::as_bytes(std::span(peer.uploading_hash)),
                        std::as_bytes(std::span(job.hash)))) {
            peer.uploading = false;
            peer.uploading_hash.fill(0);
        }

        if (hash_equals(std::as_bytes(std::span(peer.pending_hash)),
                        std::as_bytes(std::span(job.hash)))) {
            peer.pending_hash.fill(0);
        }
    }

    if (server_resource *stale =
            resource_find(std::as_bytes(std::span(job.hash)));
        stale != nullptr) {
        stale->available = false;
        stale->path.clear();
        drop_incoming(*stale);
        stale->announced = false;
    }

    if (server_resource *fresh = resource_ensure(
            std::as_bytes(std::span(job.actual)), size, job.rel);
        fresh != nullptr) {
        fresh->available = true;
        fresh->path = job.path;
        announce_available(*fresh);
    }
}

bool server_state::submit_resource_read(server_peer &peer,
                                        const server_resource &resource,
                                        engine::core::const_byte_span hash) {
    auto job = std::make_shared<resource_read>();
    job->peer = peer.id;
    hash_store(hash, job->hash);
    job->rel = resource.rel;
    job->path = resource.path;

    server_state *state_ptr = &*this;

    // The task pool copies and destroys a submitted closure on a worker where
    // nothing may throw, so the job carries the path the worker reads: a
    // captured string would put heap teardown inside that closure.
    const bool submitted = owner()->context().hashes->submit({
        .work =
            [state_ptr, job] {
                // The worker thread has no caller to unwind into, so nothing
                // it runs may escape here; a dropped job leaves the read
                // unmatched, and the peer's repeat need simply asks again.
                try {
                    try {
                        // The size probe only decides whether the file is worth
                        // loading; the digest is taken over the bytes this read
                        // really returned, so a file swapped between the two
                        // lookups can never pair a digest with other bytes. The
                        // transfer then streams the path again, and a client
                        // rejects a chunk whose whole file no longer matches.
                        const std::optional<std::size_t> size =
                            engine::platform::file::file_io::size(job->path);

                        if (size.has_value() && *size <= max_offer_bytes) {
                            std::vector<std::uint8_t> bytes;

                            if (*size != 0) {
                                bytes = engine::platform::file::file_io::read(
                                    job->path);
                            }

                            if (bytes.size() <= max_offer_bytes) {
                                const engine::core::sha256_digest digest =
                                    engine::core::sha256(bytes.data(),
                                                         bytes.size());

                                job->size =
                                    static_cast<std::uint32_t>(bytes.size());

                                std::memcpy(job->actual.data(), digest.data(),
                                            hash_size);

                                job->matched = hash_equals(
                                    std::as_bytes(std::span(job->actual)),
                                    std::as_bytes(std::span(job->hash)));
                            }
                        }
                    } catch (const std::exception &) {
                        job->size = 0;
                        job->matched = false;
                    }

                    const std::scoped_lock lock(state_ptr->reads_mutex());

                    state_ptr->reads_done().push_back(job);
                } catch (...) {
                    // A log call could itself throw on this worker, so the
                    // job records the drop: an unmatched read simply invites
                    // the peer's repeat need to ask again.
                    job->size = 0;
                    job->matched = false;
                }
            },
        .discard = {},
    });

    if (!submitted) {
        return false;
    }

    hash_store(hash, peer.pending_hash);
    reads_running().push_back(std::move(job));

    return true;
}

server_peer *server_state::peer_by_id(std::uint32_t id) {
    for (server_peer &candidate : peers()) {
        if (candidate.id == id) {
            return &candidate;
        }
    }

    return nullptr;
} // namespace

void server_state::handle_resource_need(server_peer &peer,
                                        const message_resource_need &need) {
    if (!peer.hello) {
        return;
    }

    server_resource *resource =
        resource_find(std::as_bytes(std::span(need.hash)));

    if (resource == nullptr) {
        return;
    }

    const bool already_queued = std::ranges::any_of(
        peer.transfers, [&need](const server_transfer &transfer) {
            return hash_equals(std::as_bytes(std::span(transfer.hash)),
                               std::as_bytes(std::span(need.hash)));
        });

    if (already_queued) {
        return;
    }

    if (peer.transfers.size() >= max_parallel_transfers) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    // The client repeats its need every frame until the first chunk arrives,
    // so the transfer just queued must not be queued again meanwhile.
    if (transfer_recent(peer, std::as_bytes(std::span(need.hash)), now)) {
        return;
    }

    if (!resource->available) {
        if (now - need_warn_ticks() >= need_warn_interval_ms) {
            need_warn_ticks() = now;

            engine::core::log_warning(
                engine::i18n::key::logResourceNeedUnserved,
                static_cast<unsigned long long>(peer.id),
                resource->rel.c_str());
        }

        return;
    }

    if (reads_running().size() >= server_reads_in_flight_limit) {
        return;
    }

    std::array<std::uint8_t, hash_size> hash{};
    std::memcpy(hash.data(), need.hash.data(), hash_size);

    std::size_t peer_reads = 0;

    for (const std::shared_ptr<resource_read> &pending : reads_running()) {
        if (pending->peer != peer.id) {
            continue;
        }

        if (pending->hash == hash) {
            return;
        }

        ++peer_reads;
    }

    if (peer_reads >= server_reads_per_peer_limit) {
        return;
    }

    submit_resource_read(peer, *resource, std::as_bytes(std::span(hash)));
}

void server_state::collect_reads() {
    std::vector<std::shared_ptr<resource_read>> done;

    {
        const std::scoped_lock lock(reads_mutex());
        done.swap(reads_done());
    }

    for (const std::shared_ptr<resource_read> &job : done) {
        for (std::size_t index = reads_running().size(); index-- > 0;) {
            if (reads_running().at(index) == job) {
                reads_running().erase(reads_running().begin() +
                                      static_cast<std::ptrdiff_t>(index));

                break;
            }
        }

        server_peer *peer = peer_by_id(job->peer);

        // The read is over, so the marker no longer means the peer waits for
        // anything; leaving it set would pin the resource in the prune.
        if (peer != nullptr &&
            hash_equals(std::as_bytes(std::span(peer->pending_hash)),
                        std::as_bytes(std::span(job->hash)))) {
            peer->pending_hash.fill(0);
        }

        // The file changed after it was catalogued: the room is corrected
        // instead of receiving bytes that no longer match its digest.
        if (!job->matched) {
            if (job->size != 0 && job->size <= max_offer_bytes) {
                republish_resource(*job);
            } else {
                warn_read_failed(job->path);
            }

            continue;
        }

        if (peer == nullptr || !peer->hello ||
            peer->transfers.size() >= max_parallel_transfers) {
            continue;
        }

        server_resource *resource =
            resource_find(std::as_bytes(std::span(job->hash)));

        if (resource == nullptr || !resource->available) {
            continue;
        }

        queue_read_transfer(*peer, *job);
    }
}
} // namespace manotete::game::net
