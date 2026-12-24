#ifndef MANOTETE_ENGINE_MEDIA_VOICE_MIXER_H
#define MANOTETE_ENGINE_MEDIA_VOICE_MIXER_H

#include <cstddef>
#include <deque>
#include <memory>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_voice.h"

namespace manotete::engine::media {
/// Queues spatial and dry voices under owner-scoped channels and mixes them
/// with the installed voice rule and reverb.
class voice_mixer {
  public:
    explicit voice_mixer(SDL_Mutex *lock);
    ~voice_mixer();
    voice_mixer(const voice_mixer &) = delete;
    voice_mixer &operator=(const voice_mixer &) = delete;
    voice_mixer(voice_mixer &&) = delete;
    voice_mixer &operator=(voice_mixer &&) = delete;

    void append_voice(const audio_detail::voice_identity &identity,
                      const clip &chunk, const voice_pose &source, bool last,
                      const void *owner);

    void append_dry_voice(const clip &chunk, const void *owner);
    void stop_voices(const void *owner);
    void set_rule(voice_rule rule);
    void set_listener(const voice_listener &listener);
    void set_volume(float volume);

    /// Mixes the queued voices while the caller holds the audio lock.
    void mix(float *buffer, std::size_t frames);

    [[nodiscard]] const std::deque<audio_detail::voice_channel> &
    channels() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_VOICE_MIXER_H
