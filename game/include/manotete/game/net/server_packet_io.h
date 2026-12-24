#ifndef MANOTETE_GAME_NET_SERVER_PACKET_IO_H
#define MANOTETE_GAME_NET_SERVER_PACKET_IO_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
/// The reused packet and snapshot buffers of a serving room.
class server_packet_io {
  public:
    server_packet_io();
    ~server_packet_io();
    server_packet_io(const server_packet_io &) = delete;
    server_packet_io &operator=(const server_packet_io &) = delete;
    server_packet_io(server_packet_io &&) = delete;
    server_packet_io &operator=(server_packet_io &&) = delete;

    /// The scratch buffer every streamed download chunk is framed in, kept for
    /// the room like the voice buffer instead of a fresh sixteen-kilobyte stack
    /// array per pass.
    std::vector<std::uint8_t> &download_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &download_buffer() const;

    /// The buffer every room snapshot is encoded into: the broadcast runs at
    /// the merge cadence, so one growing vector serves the whole serving life
    /// instead of allocating a packet per frame.
    std::vector<std::uint8_t> &room_packet();

    [[nodiscard]] const std::vector<std::uint8_t> &room_packet() const;

    /// The scratch packet every catalog batch is encoded into, reused instead
    /// of building a fresh vector for each peer and each published row.
    std::vector<std::uint8_t> &catalog_packet();

    [[nodiscard]] const std::vector<std::uint8_t> &catalog_packet() const;

    /// The rows one catalog batch is assembled in before encoding, kept on the
    /// room so sending a catalog needs no per-call batch allocation.
    std::array<message_catalog_entry, catalog_batch_limit> &catalog_batch();

    [[nodiscard]] const std::array<message_catalog_entry, catalog_batch_limit> &
    catalog_batch() const;

    /// The scratch packet a role's history restore is encoded into; the send
    /// copies the bytes before it returns, so one buffer serves every restore.
    std::vector<std::uint8_t> &history_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &history_buffer() const;

    /// The standing presences rebuilt in place for the shared standing rules;
    /// joining and leaving run on every move and command, so the room reuses
    /// one vector instead of allocating a room list per call.
    std::vector<message_player> &standing_buffer();

    [[nodiscard]] const std::vector<message_player> &standing_buffer() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_PACKET_IO_H
