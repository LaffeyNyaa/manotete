#ifndef MANOTETE_GAME_PLAY_MUSIC_H
#define MANOTETE_GAME_PLAY_MUSIC_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "manotete/game/net/protocol.h"

namespace manotete::engine::media {
class audio;
}

namespace manotete::game::play {
struct map;

/// The authoritative index after one update, and whether it was advanced here
/// so the host can publish the change.
struct music_update_result {
    std::uint32_t index = net::no_music_index;
    bool advanced = false;
};

/// Selects and advances background music for the room.
class music_director {
  public:
    music_director();
    ~music_director();
    music_director(const music_director &) = delete;
    music_director &operator=(const music_director &) = delete;
    music_director(music_director &&) = delete;
    music_director &operator=(music_director &&) = delete;

    /// Reconciles the scene and the authoritative global index with playback.
    /// `scene` may be empty; `advance_at_end` is set only where this machine
    /// owns the playlist sequence (the host, or a legacy replay that carries no
    /// music journal). Without it the current track loops until another
    /// instruction arrives, which is what a client, a replay, the menu backdrop
    /// and the script editor need. An unchanged selection keeps its progress
    /// instead of restarting, and every start, stop and switch fades.
    music_update_result update(const map &room_map, std::optional<int> scene,
                               engine::media::audio &audio,
                               std::uint32_t global_index, bool advance_at_end);

    /// Stops playback, e.g. when the session closes. A director that another
    /// one already replaced at the audio output leaves it alone.
    void stop(engine::media::audio &audio);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/// True when `owner` is the token that started the track audible right now.
/// Only that owner may stop it: another part of the UI can already have taken
/// the output over, and a teardown that stopped it through a stale token would
/// silence the track the newcomer just started.
bool music_owned_by(const void *owner);

/// Makes `owner` the token of the audible track without touching it, so the
/// music director leaves the sound alone while e.g. the map editor previews a
/// track, and reclaims its own music once the token is released. Passing null
/// clears the token without stopping anything.
void claim_music(const void *owner);

/// Fades the audible track out when `owner` owns it; any other owner's track
/// keeps playing, so only the owner that started the sound may end it.
void release_music(engine::media::audio &audio, const void *owner);

/// Returns the global playlist in map order.
std::vector<std::size_t> global_playlist(const map &room_map);

/// Resolves the track the scene points at; empty when the scene has no music,
/// when its index falls outside the map, or when there is no scene at all.
std::optional<std::size_t> track_for_scene(const map &room_map,
                                           std::optional<int> scene);
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_MUSIC_H
