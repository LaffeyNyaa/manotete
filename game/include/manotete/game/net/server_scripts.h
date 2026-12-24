#ifndef MANOTETE_GAME_NET_SERVER_SCRIPTS_H
#define MANOTETE_GAME_NET_SERVER_SCRIPTS_H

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
/// The room scripts and their publish queues of a serving room.
class server_scripts {
  public:
    server_scripts();
    ~server_scripts();
    server_scripts(const server_scripts &) = delete;
    server_scripts &operator=(const server_scripts &) = delete;
    server_scripts(server_scripts &&) = delete;
    server_scripts &operator=(server_scripts &&) = delete;

    /// The scripts this room holds and the one playback it can run; host
    /// library scripts read from the host's library, while uploaded snapshots
    /// resolve their files from their own extracted store.
    std::vector<server_script> &scripts();

    [[nodiscard]] const std::vector<server_script> &scripts() const;

    struct server_script_playback &script_playback();
    [[nodiscard]] const struct server_script_playback &script_playback() const;

    /// The next id a script voice takes; scripts own their own range so a voice
    /// never mixes with a preset or a synthesized utterance.
    std::uint32_t &next_script_utterance();

    [[nodiscard]] const std::uint32_t &next_script_utterance() const;

    /// Counts the script adds the room has seen, so a publish batch can tell
    /// whether its entry is still the one it was hashed for.
    std::uint32_t &script_generation();

    [[nodiscard]] const std::uint32_t &script_generation() const;

    /// Script assets hashing on a worker; the main thread registers them in
    /// batch order, which keeps a script's catalog entries ordered.
    std::mutex &script_publish_mutex();

    [[nodiscard]] const std::mutex &script_publish_mutex() const;

    std::deque<script_publish_batch> &script_publish_done();

    [[nodiscard]] const std::deque<script_publish_batch> &
    script_publish_done() const;

    /// The per-room root uploaded snapshots extract under, removed with the
    /// room; empty until the first snapshot is prepared.
    std::string &script_room_dir();

    [[nodiscard]] const std::string &script_room_dir() const;

    /// Extracted snapshot libraries kept alive after their entries are
    /// removed, because a playback or a download may still read them.
    std::vector<std::shared_ptr<data::store>> &script_stores();

    [[nodiscard]] const std::vector<std::shared_ptr<data::store>> &
    script_stores() const;

    /// Snapshot archives extracting and hashing on a worker; the main thread
    /// registers their catalog files in completion order.
    std::mutex &script_snapshot_mutex();

    [[nodiscard]] const std::mutex &script_snapshot_mutex() const;

    std::deque<script_snapshot_result> &script_snapshot_done();

    [[nodiscard]] const std::deque<script_snapshot_result> &
    script_snapshot_done() const;

    /// The last ScriptList broadcast, so the frame loop only sends a new list
    /// when some row's uploaded, published or synced state changed.
    message_script_list &script_list_sent();

    [[nodiscard]] const message_script_list &script_list_sent() const;

    bool &script_list_valid();
    [[nodiscard]] const bool &script_list_valid() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_SCRIPTS_H
