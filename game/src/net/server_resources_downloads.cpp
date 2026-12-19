#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_resource_read.h"

namespace manotete::game::net {
namespace {
/// Sends one chunk of one transfer; false means the cached file cannot serve it
/// any more, so the transfer was rewound to its first chunk instead of being
/// finished.
bool send_transfer_chunk(server_state &state, server_peer &peer,
                         server_transfer &transfer, std::uint8_t *buffer) {
    const resource_part_span span =
        frame_resource_part(buffer, std::as_bytes(std::span(transfer.hash)),
                            {
                                .chunk_index = transfer.index,
                                .chunk_count = transfer.chunk_count,
                                .total_size = transfer.size,
                            });

    if (!state.stream_handles.contains(transfer.path)) {
        state.stream_handles.emplace(
            transfer.path, engine::platform::file::stream::open(transfer.path));
    }

    std::unique_ptr<engine::platform::file::stream> &read_handle =
        state.stream_handles.at(transfer.path);

    const std::span<std::uint8_t, std::dynamic_extent> whole{
        buffer, sizeof(message_resource_part)};

    if (read_handle == nullptr ||
        !read_handle->read_at(
            span.offset, whole.subspan(sizeof(message_resource_part)).data(),
            span.bytes)) {
        // The cached file cannot serve this chunk any more. The transfer
        // rewinds instead of finishing: a finished one would be remembered as
        // delivered, and the peer's next request would be refused for the
        // grace period while it actually holds only a prefix of the file.
        warn_read_failed(state, transfer.path);

        state.stream_handles.erase(transfer.path);
        transfer.index = 0;

        return false;
    }

    state.send_bulk(peer.id, msg::ResourcePart, buffer,
                    sizeof(message_resource_part) + span.bytes);

    ++transfer.index;

    return true;
}

/// Streams one peer's queued transfers for this frame, then forgets the ones
/// that finished; a peer whose cached file broke stops here, because its
/// rewound transfer has to start over on a later frame.
void send_peer_transfers(server_state &state, server_peer &peer,
                         std::uint64_t now, std::uint8_t *buffer) {
    std::uint32_t sent = 0;
    bool aborted = false;

    while (sent < server_chunks_per_frame && !aborted) {
        bool progress = false;

        for (server_transfer &transfer : peer.transfers) {
            if (sent >= server_chunks_per_frame) {
                break;
            }

            if (transfer.index >= transfer.chunk_count) {
                continue;
            }

            if (!send_transfer_chunk(state, peer, transfer, buffer)) {
                aborted = true;
                break;
            }

            ++sent;
            progress = true;
        }

        if (!progress) {
            break;
        }
    }

    // Finished transfers are remembered before they are erased, so the peer's
    // repeated need does not restart a file it just received.
    for (std::size_t index = peer.transfers.size(); index-- > 0;) {
        const server_transfer &transfer = peer.transfers.at(index);

        if (transfer.index < transfer.chunk_count) {
            continue;
        }

        server_state::remember_transfer(
            peer, std::as_bytes(std::span(transfer.hash)), now);

        // Dropping the handle here closes the file the moment its last chunk
        // went out; a peer still streaming the same path reopens it on its
        // next chunk, which costs one open rather than one per chunk.
        state.stream_handles.erase(transfer.path);

        peer.transfers.erase(peer.transfers.begin() +
                             static_cast<std::ptrdiff_t>(index));
    }
}
} // namespace

void server_state::update_downloads() {
    // Clearing before resizing re-zeroes the kept allocation each pass, the
    // way the stack scratch did: a chunk never inherits the previous frame's
    // tail bytes.
    download_buffer.clear();

    download_buffer.resize(sizeof(message_resource_part) + chunk_size);

    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : peers) {
        if (peer.transfers.empty()) {
            continue;
        }

        // A peer still draining the chunks already queued gets nothing new
        // this frame; queueing ahead of the drain only grows ENet's buffers.
        if (owner != nullptr && owner->server != nullptr &&
            owner->server->queued_bytes(
                {.peer = peer.id, .cap = server_send_window_bytes}) >=
                server_send_window_bytes) {
            continue;
        }

        send_peer_transfers(*this, peer, now, download_buffer.data());
    }
}
} // namespace manotete::game::net
