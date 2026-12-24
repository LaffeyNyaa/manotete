#ifndef MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_H
#define MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_H

#include <cstddef>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

namespace manotete::engine::media {
/// Owns the current background track, its deferred switch or stop, its fade
/// envelope and its decode workers. The caller handles the device stream and
/// only calls play while that stream is open.
class music_player {
  public:
    explicit music_player(SDL_Mutex *lock);
    ~music_player();
    music_player(const music_player &) = delete;
    music_player &operator=(const music_player &) = delete;
    music_player(music_player &&) = delete;
    music_player &operator=(music_player &&) = delete;

    void play(const std::string &path, float gain, bool loop,
              float fade_seconds);

    void stop(float fade_seconds);
    void set_loop(bool loop);
    void set_volume(float volume);

    /// Mixes at most one block while the caller holds the audio lock.
    void mix(float *buffer, std::size_t frames);

    [[nodiscard]] bool active() const;
    bool take_ended();
    bool take_failed();

    /// Joins the decode workers before the stream and lock they read are freed.
    void join_decoders();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_H
