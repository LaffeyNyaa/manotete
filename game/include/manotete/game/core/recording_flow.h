#ifndef MANOTETE_GAME_CORE_RECORDING_FLOW_H
#define MANOTETE_GAME_CORE_RECORDING_FLOW_H

#include <cstddef>
#include <memory>
#include <string>

namespace manotete::game::play {
struct driver;
struct room;
} // namespace manotete::game::play

namespace manotete::game::recording {
class library;
class playback;
class recorder;
} // namespace manotete::game::recording

namespace manotete::game::core {
class game;

/// Owns the recording library, session recorder, playback and replay timeline
/// readouts.
class recording_flow {
  public:
    explicit recording_flow(game &owner);

    ~recording_flow();
    recording_flow(const recording_flow &) = delete;
    recording_flow &operator=(const recording_flow &) = delete;
    recording_flow(recording_flow &&) = delete;
    recording_flow &operator=(recording_flow &&) = delete;

    /// Starts playing one recording on the replay screen.
    /// @param directory Directory of the recording package.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void start_playback(const std::string &directory);

    /// Leaves the replay screen, releasing its playback and room resources.
    /// @throws std::bad_alloc when releasing playback allocates.
    void stop_playback();

    /// Jumps the replay timeline; playback prepares the new state on a worker
    /// and pauses while the user drags.
    /// @param seconds Target position in seconds.
    /// @throws std::bad_alloc when submitting the seek allocates.
    void request_seek(double seconds);

    void toggle_pause();

    /// Starts recording the session the game plays, once it entered the room.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void begin_session_recording();

    /// Explicitly saves the current recording when the game is left.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void end_session_recording();

    /// Advances recording, playback and menu background work.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update();

    /// Finishes the recorder and drops playback before pools are joined.
    /// @throws std::bad_alloc or std::runtime_error when finishing the
    ///         recording performs I/O.
    void shutdown();

    [[nodiscard]] recording::library *library();
    [[nodiscard]] const recording::library *library() const;
    void set_library(std::unique_ptr<recording::library> value);
    [[nodiscard]] recording::recorder *recorder();
    void set_recorder(std::unique_ptr<recording::recorder> value);
    [[nodiscard]] recording::playback *playback();
    [[nodiscard]] double play_position() const;
    void set_play_position(double value);
    [[nodiscard]] double play_duration() const;
    void set_play_duration(double value);
    [[nodiscard]] bool play_loading() const;
    void set_play_loading(bool value);
    [[nodiscard]] bool play_failed() const;
    void set_play_failed(bool value);
    [[nodiscard]] bool play_paused() const;
    void set_play_paused(bool value);
    [[nodiscard]] bool play_seeking() const;
    void set_play_seeking(bool value);
    [[nodiscard]] std::size_t recording_export_index() const;
    void set_recording_export_index(std::size_t value);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_RECORDING_FLOW_H
