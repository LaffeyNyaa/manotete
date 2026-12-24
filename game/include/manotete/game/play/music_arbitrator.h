#ifndef MANOTETE_GAME_PLAY_MUSIC_ARBITRATOR_H
#define MANOTETE_GAME_PLAY_MUSIC_ARBITRATOR_H

#include <memory>

namespace manotete::engine::media {
class audio;
}

namespace manotete::game::play {
/// Tracks which player owns the audible music for one game instance, so a
/// player torn down after another one took the output over never silences it.
class music_arbitrator {
  public:
    music_arbitrator();
    ~music_arbitrator();
    music_arbitrator(const music_arbitrator &) = delete;
    music_arbitrator &operator=(const music_arbitrator &) = delete;
    music_arbitrator(music_arbitrator &&) = delete;
    music_arbitrator &operator=(music_arbitrator &&) = delete;

    /// Whether `candidate` is the token that started the audible track.
    /// @param candidate Token of the player to check.
    /// @return True when it matches the current owner.
    [[nodiscard]] bool owned_by(const void *candidate) const;

    /// Whether the output is free or already owned by `candidate`.
    /// @param candidate Token of the player asking to start or restart.
    /// @return True when `candidate` may reach the audio output.
    [[nodiscard]] bool free_or_owned_by(const void *candidate) const;

    /// Makes `candidate` the owner without touching playback; passing null
    /// clears the token.
    /// @param candidate Token of the new owner, or null to clear it.
    void claim(const void *candidate);

    /// Clears ownership when `candidate` is the current owner.
    /// @param candidate Token of the player giving up ownership.
    void release(const void *candidate);

    /// Fades the audible track out when `candidate` owns it, then clears the
    /// token; another owner's track keeps playing.
    /// @param audio Audio device that started the track.
    /// @param candidate Token of the player ending the track.
    /// @throws std::runtime_error when stopping the audio device fails.
    void release_music(engine::media::audio &audio, const void *candidate);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_MUSIC_ARBITRATOR_H
