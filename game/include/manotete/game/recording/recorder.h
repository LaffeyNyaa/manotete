#ifndef MANOTETE_GAME_RECORDING_RECORDER_H
#define MANOTETE_GAME_RECORDING_RECORDER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/game/net/protocol.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::net {
class session;
}

namespace manotete::game::play {
struct script_line;
}

namespace manotete::game::recording {
/// Records one finished game session into a self-contained directory under the
/// recordings root. The recorder copies every asset it needs, captures all
/// room broadcasts, text and voice, and flushes the journal from a worker
/// thread so a crash loses at most one flush interval.
class recorder {
  public:
    /// Creates the recording directory and writes the map, the character
    /// definitions known at entry and the initial manifest.
    /// @param game Running game supplying the user data directory.
    /// @param session Live session whose room is recorded.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    recorder(core::game &game, net::session &session);

    ~recorder();

    recorder(const recorder &) = delete;
    recorder &operator=(const recorder &) = delete;
    recorder(recorder &&) = delete;
    recorder &operator=(recorder &&) = delete;

    void capture_room(const net::message_room_state &state);

    /// Captures an utterance; `scene` is the speaker's scene.
    /// @throws std::bad_alloc when queueing the captured event allocates.
    void capture_chat(const net::message_chat &chat, std::int32_t scene);

    /// Captures a map-wide broadcast as a speakerless chat event that reaches
    /// every scene.
    void capture_broadcast(const net::message_broadcast &broadcast);

    /// Captures one streamed voice chunk of an utterance, assembling its clip
    /// until the closing chunk arrives.
    void capture_voice(const net::message_voice &message,
                       const std::int16_t *samples, std::size_t frame_count);

    void capture_voice_status(const net::message_voice_status &message);

    /// Captures an authoritative global music ordinal, ignoring repeats.
    void capture_music(std::uint32_t index);

    /// Captures a script playback start or end, as the server announced it.
    void capture_script_state(const net::message_script_state &state);

    /// Captures one staged script line. The journal keeps the wire's
    /// room-relative asset names; `staged` carries the local files this client
    /// resolved for them, and each one is copied into the package under its
    /// relative name so a replay resolves the same names against the recording.
    /// @throws std::bad_alloc when queueing the copied assets allocates.
    void capture_script_line(
        const net::message_script_line &line,
        /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
        const play::script_line &staged);

    /// Captures one authoritative item action outcome. When the outcome carries
    /// an image, the cached WebP is copied into the package under its
    /// content-addressed name; an image that has not arrived here yet is
    /// retried on later updates and skipped if it never does.
    /// @throws std::bad_alloc when queueing the captured event allocates.
    void capture_item(const net::message_item_event &event);

    /// Advances background copies, encodes and journal flushes.
    void update();

    /// @throws std::bad_alloc or std::runtime_error on allocation or teardown
    /// I/O. Explicitly saves everything and closes the recording. All remaining
    /// work keeps running on the worker; nothing may be captured afterwards.
    /// @throws std::bad_alloc or std::runtime_error on allocation or teardown
    /// I/O.
    void finish();

    /// True once the directory is complete and has its done marker.
    [[nodiscard]] bool finished() const;

    [[nodiscard]] bool failed() const;

    [[nodiscard]] const std::string &directory() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/// Prunes the recordings root to the count and size limits, always keeping the
/// newest recording and never removing `keep_directory`. Runs on a worker.
void prune_recordings(const std::string &root, std::string_view keep_directory);

/// Recovers unfinished recordings left by a previous run.
class recorder_ops {
  public:
    /// Finalizes recordings left behind by a crashed session, before the
    /// library is first shown. Runs on a worker.
    static void recover_recordings(const std::string &root);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_RECORDER_H
