#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_STATE_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_STATE_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/voice_reverb.h"

namespace manotete::engine::media::audio_detail {
inline constexpr int audio_rate = 48000;
inline constexpr int audio_channels = 2;

/** Everything the device callback mixes; the audio class owns exactly one. */
struct audio_state {
    SDL_AudioStream *stream = nullptr;
    SDL_Mutex *lock = nullptr;
    std::deque<voice_channel> channels;
    std::array<float, 3> listener_position{};
    float listener_yaw = 0.0F;
    std::uint64_t listener_context = 0;
    voice_rule rule;
    float music_volume = 0.05F;
    float voice_volume = 1.0F;
    voice_reverb reverb;
    std::vector<float> mix_buffer;
    music_playback music;
    music_request music_next;
    music_fade music_envelope;
    bool music_stopping = false;
    std::atomic<bool> music_end_flag{false};
    std::atomic<bool> music_fail_flag{false};

    /** The music decode threads; the device teardown joins them before it
        frees the stream and the lock, so no decoder outlives what it reads. */
    core::background_task_set music_decoders;
};

/** SDL device callback; userdata is the owning audio_state. */
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       int additional_amount, int total_amount);

/** Holds the audio lock for one scope. The pointer member keeps the mix path
    heap-free, and the destructor unlocks so a throwing queue append cannot
    strand the device callback; a null mutex skips locking because the device
    never opened and no callback can race. */
class state_guard {
  public:
    explicit state_guard(SDL_Mutex *mutex) : lock(mutex) {}
    ~state_guard();

    state_guard(const state_guard &) = delete;
    state_guard &operator=(const state_guard &) = delete;
    state_guard(state_guard &&) = delete;
    state_guard &operator=(state_guard &&) = delete;

    SDL_Mutex *lock = nullptr;
};

state_guard lock_state(audio_state &state);
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_STATE_H
