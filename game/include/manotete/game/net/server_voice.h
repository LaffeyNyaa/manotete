#ifndef MANOTETE_GAME_NET_SERVER_VOICE_H
#define MANOTETE_GAME_NET_SERVER_VOICE_H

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
/// The preset and broadcast voice streams of a serving room.
class server_voice {
  public:
    server_voice();
    ~server_voice();
    server_voice(const server_voice &) = delete;
    server_voice &operator=(const server_voice &) = delete;
    server_voice(server_voice &&) = delete;
    server_voice &operator=(server_voice &&) = delete;

    /// The next id a preset utterance takes; preset voices own the top half of
    /// the utterance range so the synthesizer never reuses one.
    std::uint32_t &next_preset_utterance();

    [[nodiscard]] const std::uint32_t &next_preset_utterance() const;

    /// The broadcast voices the bots are still waiting on, so a bot speaks only
    /// after the previous utterance's audio really drained instead of after a
    /// text estimate of its length.
    std::vector<server_voice_stream> &voice_streams();

    [[nodiscard]] const std::vector<server_voice_stream> &voice_streams() const;

    /// The send buffer every broadcast voice chunk is built in: the network
    /// layer copies a packet before `send` returns, so one vector serves every
    /// chunk of a frame and only grows when a chunk needs more than it holds.
    std::vector<std::uint8_t> &voice_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &voice_buffer() const;

    /// Guards `preset_pending` and `preset_done`; the decode workers push, the
    /// main thread drains.
    std::mutex &preset_mutex();

    [[nodiscard]] const std::mutex &preset_mutex() const;

    /// Preset voices decoding on a worker; a speaker keeps at most one.
    std::vector<std::shared_ptr<preset_voice>> &preset_pending();

    [[nodiscard]] const std::vector<std::shared_ptr<preset_voice>> &
    preset_pending() const;

    std::deque<std::shared_ptr<preset_voice>> &preset_done();

    [[nodiscard]] const std::deque<std::shared_ptr<preset_voice>> &
    preset_done() const;

    /// Preset voices decoded and streaming their chunks in real time.
    std::vector<std::shared_ptr<preset_voice>> &preset_streams();

    [[nodiscard]] const std::vector<std::shared_ptr<preset_voice>> &
    preset_streams() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_VOICE_H
