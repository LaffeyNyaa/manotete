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

void warn_read_failed(server_state &state, std::string_view path) {
    const std::uint64_t now = SDL_GetTicks();

    if (now - state.read_warn_ticks < need_warn_interval_ms) {
        return;
    }

    state.read_warn_ticks = now;

    engine::core::log_warning(engine::i18n::key::logResourceReadFailed, path);
}

namespace {
/// Replaces the digest a changed file was catalogued under with the digest of
/// its new bytes, so the room keeps addressing the resource by content and no
/// peer ever receives bytes that no longer match what it asked for.
void republish_resource(server_state &state, const resource_read &job) {
    const std::uint32_t size = job.size;

    std::size_t updated = 0;

    for (server_catalog_entry &entry : state.catalog) {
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
            state.resource_find(std::as_bytes(std::span(entry.hash)));

        const message_catalog_entry message =
            server_detail::catalog_message(entry, resource);

        server_detail::broadcast_catalog_entries(state, {&message, 1});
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
    for (server_peer &peer : state.peers) {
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
            state.resource_find(std::as_bytes(std::span(job.hash)));
        stale != nullptr) {
        stale->available = false;
        stale->path.clear();
        state.drop_incoming(*stale);
        stale->announced = false;
    }

    if (server_resource *fresh = state.resource_ensure(
            std::as_bytes(std::span(job.actual)), size, job.rel);
        fresh != nullptr) {
        fresh->available = true;
        fresh->path = job.path;
        state.announce_available(*fresh);
    }
}

/// Submits one cache read to the room's hash worker and records the peer's
/// wait; the worker re-hashes the file off the frame loop, because bytes that
/// changed after the catalog was built must never reach the room. False means
/// the worker refused the job, so the peer's marker stays clear and its repeat
/// need may retry.
bool submit_resource_read(server_state &state, server_peer &peer,
                          const server_resource &resource,
                          engine::core::const_byte_span hash) {
    auto job = std::make_shared<resource_read>();
    job->peer = peer.id;
    hash_store(hash, job->hash);
    job->rel = resource.rel;
    job->path = resource.path;

    server_state *state_ptr = &state;

    // The task pool copies and destroys a submitted closure on a worker where
    // nothing may throw, so the job carries the path the worker reads: a
    // captured string would put heap teardown inside that closure.
    const bool submitted = state.owner->hashes->submit({
        .work =
            [state_ptr, job] {
                // The worker thread has no caller to unwind into, so nothing
                // it runs may escape here; a dropped job leaves the read
                // unmatched, and the peer's repeat need simply asks again.
                try {
                    try {
                        const std::optional<std::size_t> size =
                            engine::platform::file::size(job->path);

                        if (size.has_value() && *size <= max_offer_bytes) {
                            job->size = static_cast<std::uint32_t>(*size);

                            const engine::core::sha256_digest digest =
                                engine::core::sha256_file(job->path);

                            std::memcpy(job->actual.data(), digest.data(),
                                        hash_size);

                            job->matched = hash_equals(
                                std::as_bytes(std::span(job->actual)),
                                std::as_bytes(std::span(job->hash)));
                        }
                    } catch (const std::exception &) {
                        job->size = 0;
                        job->matched = false;
                    }

                    const std::scoped_lock lock(state_ptr->reads_mutex);

                    state_ptr->reads_done.push_back(job);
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
    state.reads_running.push_back(std::move(job));

    return true;
}

/// The peer with this id, or nullptr once it left the room.
server_peer *peer_by_id(server_state &state, std::uint32_t id) {
    for (server_peer &candidate : state.peers) {
        if (candidate.id == id) {
            return &candidate;
        }
    }

    return nullptr;
}

/// Queues the transfer of one matched read, unless the peer can no longer take
/// it; the peer's repeat need then finds the transfer already queued.
void queue_read_transfer(server_peer &peer, const resource_read &job) {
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
        if (now - need_warn_ticks >= need_warn_interval_ms) {
            need_warn_ticks = now;

            engine::core::log_warning(
                engine::i18n::key::logResourceNeedUnserved,
                static_cast<unsigned long long>(peer.id),
                resource->rel.c_str());
        }

        return;
    }

    if (reads_running.size() >= server_reads_in_flight_limit) {
        return;
    }

    std::array<std::uint8_t, hash_size> hash{};
    std::memcpy(hash.data(), need.hash.data(), hash_size);

    std::size_t peer_reads = 0;

    for (const std::shared_ptr<resource_read> &pending : reads_running) {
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

    submit_resource_read(*this, peer, *resource,
                         std::as_bytes(std::span(hash)));
}

void server_state::collect_reads() {
    std::vector<std::shared_ptr<resource_read>> done;

    {
        const std::scoped_lock lock(reads_mutex);
        done.swap(reads_done);
    }

    for (const std::shared_ptr<resource_read> &job : done) {
        for (std::size_t index = reads_running.size(); index-- > 0;) {
            if (reads_running.at(index) == job) {
                reads_running.erase(reads_running.begin() +
                                    static_cast<std::ptrdiff_t>(index));

                break;
            }
        }

        server_peer *peer = peer_by_id(*this, job->peer);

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
                republish_resource(*this, *job);
            } else {
                warn_read_failed(*this, job->path);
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
