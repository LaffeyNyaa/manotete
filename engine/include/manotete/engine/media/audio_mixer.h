#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_MIXER_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_MIXER_H

#include <deque>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/state_guard.h"

namespace manotete::engine::media {
/// Owns the SDL audio device, the shared mixer lock, the callback buffer and
/// the music and voice sub-mixers.
class audio_mixer {
  public:
    audio_mixer();
    ~audio_mixer();
    audio_mixer(const audio_mixer &) = delete;
    audio_mixer &operator=(const audio_mixer &) = delete;
    audio_mixer(audio_mixer &&) = delete;
    audio_mixer &operator=(audio_mixer &&) = delete;

    void open();
    void close();

    /// Installs the stream and sizes the callback's mix buffer once.
    void set_stream(SDL_AudioStream *stream);

    void reserve_mix_buffer();
    void on_device_callback(SDL_AudioStream *stream, int additional_amount);
    [[nodiscard]] state_guard lock();

    void set_music_volume(float volume);

    void play_music(const std::string &path, float gain, bool loop,
                    float fade_seconds = music_fade_seconds);

    void stop_music(float fade_seconds = music_fade_seconds);
    void set_music_loop(bool loop);
    [[nodiscard]] bool music_active() const;
    bool music_ended();
    bool music_failed();

    void set_voice_volume(float volume);
    void set_rule(voice_rule rule);
    void set_listener(const voice_listener &listener);

    void append_voice(const audio_detail::voice_identity &identity,
                      const clip &chunk, const voice_pose &source, bool last,
                      const void *owner);

    void append_dry_voice(const clip &chunk, const void *owner);
    void stop_voices(const void *owner);

    [[nodiscard]] const std::deque<audio_detail::voice_channel> &
    voice_channels() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

namespace audio_detail {
/// Signature is pinned by SDL_AudioStreamCallback: the adjacent int pair is
/// part of the C ABI, so bundling it would break the registration.
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                       int additional_amount, int total_amount);
} // namespace audio_detail
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_MIXER_H
