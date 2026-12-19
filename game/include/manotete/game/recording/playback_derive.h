#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_DERIVE_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_DERIVE_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/replay_state.h"

/// What a playback's background workers hand to the main thread: one finished
/// derivation of the room at a point in time, and the queue the main thread
/// drains every frame while it also reaps the workers.
namespace manotete::game::recording {
/// One finished derivation of a room as it looked at a point in time.
struct replay_derive_result {
    bool initial = false;
    bool ok = false;
    std::uint64_t serial = 0;
    std::uint64_t time_ms = 0;
    std::string error;
    std::string detail;
    std::shared_ptr<const replay_source> source;
    manifest meta;
    play::room room;
    replay_cursor cursor;
    std::vector<std::size_t> voices;
};

/// What the derivation workers deposit and the main thread collects.
struct replay_derive_sink {
    std::mutex mutex;
    std::deque<std::shared_ptr<replay_derive_result>> results;

    /// The camera the interface asked for while the recording still loaded.
    std::shared_ptr<std::atomic<int>> camera;
};

/// The mailbox value meaning "no camera scene yet": the atomic hand-off cannot
/// hold an optional, so readers map this int back to an empty one.
inline constexpr int camera_scene_none = -1;

/// Reads the manifest and every definition, then derives the room at the
/// recording start. Runs on a worker thread.
void run_load_job(const std::shared_ptr<replay_derive_sink> &sink,
                  const std::string &directory,
                  std::uint64_t history_revision_seed);

/// What one background derivation is asked to build: which request it answers,
/// what the camera showed, and where in the journal the room starts. The
/// scalars are plain counts, so they travel as one request instead of a run of
/// adjacent integers a caller could transpose without a warning.
struct derive_request {
    std::uint64_t serial = 0;
    std::optional<int> camera_scene;
    bool voice_synthesis = false;
    replay_position position;
};

/// Re-derives the room of one recording at a target time and camera scene.
/// Runs on a worker thread.
void run_derive_job(const std::shared_ptr<replay_derive_sink> &sink,
                    const std::shared_ptr<const replay_source> &source,
                    const derive_request &request);

/// Formats before music events existed still need a background track, so they
/// keep the old local sequence instead of a fixed journal index.
bool has_music_events(const replay_source &source);

/// The manifest values shown in the window title bar: room and map when both
/// are recorded, otherwise whatever identifies the recording.
std::string compose_room_label(const manifest &meta);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_DERIVE_H
