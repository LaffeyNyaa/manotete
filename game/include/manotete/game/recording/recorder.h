#ifndef MANOTETE_GAME_RECORDING_RECORDER_H
#define MANOTETE_GAME_RECORDING_RECORDER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/game/net/protocol.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::net {
struct session;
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
    recorder(core::state &game, net::session &session);

    ~recorder();

    recorder(const recorder &) = delete;
    recorder &operator=(const recorder &) = delete;
    recorder(recorder &&) = delete;
    recorder &operator=(recorder &&) = delete;

    void capture_room(const net::message_room_state &state);

    /// Captures an utterance; `scene` is the speaker's scene.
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
    void capture_script_line(const net::message_script_line &line,
                             const play::script_line &staged);

    /// Advances background copies, encodes and journal flushes.
    void update();

    /// Explicitly saves everything and closes the recording. All remaining
    /// work keeps running on the worker; nothing may be captured afterwards.
    void finish();

    /// True once the directory is complete and has its done marker.
    [[nodiscard]] bool finished() const;

    [[nodiscard]] bool failed() const;

    [[nodiscard]] const std::string &directory() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/// Starts recording the session the game just entered, when one is running
/// and none is being finalized.
void start_recording(core::state &game);

/// Runs the explicit save triggered by leaving the game, keeping the recorder
/// alive in the background until it is complete.
void finish_recording(core::state &game);

/// Advances the recorder of the game; call once per frame.
void update_recording(core::state &game);

/// Prunes the recordings root to the count and size limits, always keeping the
/// newest recording and never removing `keep_directory`. Runs on a worker.
void prune_recordings(const std::string &root, std::string_view keep_directory);

/// Finalizes recordings left behind by a crashed session, before the library
/// is first shown. Runs on a worker.
void recover_recordings(const std::string &root);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_RECORDER_H
