#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/media/audio.h"
#include "mano/engine/media/reverb.h"

namespace mano::engine::media::audio_detail {

inline constexpr int audio_rate = 48000;
inline constexpr int audio_channels = 2;
inline constexpr float voice_gain_smoothing = 0.25f;
inline constexpr std::size_t music_ring_frames = 65536;

/** One utterance of one speaker, filled chunk by chunk while it streams. The
    first chunk fixes its source scene so every following chunk of the same
    utterance keeps sounding from where it started. */
struct voice_utterance {
    std::uint32_t id = 0;
    std::vector<float> samples;
    int sample_rate = 0;
    double position = 0.0;
    std::array<float, 3> source_position{};
    int source_scene = -1;
    bool source_indoor_echo = false;
    wall_filter filter;
    voice_gains target;
    float gain_left = 0.0f;
    float gain_right = 0.0f;
    bool ended = false;
};

struct voice_channel {
    std::uint32_t speaker = 0;
    std::deque<voice_utterance> utterances;
};

/** Decoded music shared by its decode thread and the mix callback; the
    atomics are the only synchronisation between the two. */
struct music_ring {
    explicit music_ring(std::size_t frames) : data(frames * 2U) {}

    std::size_t capacity() const { return data.size() / 2U; }

    std::vector<float> data;
    std::atomic<std::uint64_t> read{0};
    std::atomic<std::uint64_t> write{0};
    std::atomic<int> sample_rate{0};
    std::atomic<bool> loop{false};
    std::atomic<bool> cancel{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> failed{false};
};

struct music_playback {
    std::shared_ptr<music_ring> stream;
    std::string path;
    double position = 0.0;
    float source_gain = 1.0f;
    bool finished = false;
};

/** A track that waits for the outgoing one to fade out, or the stop that waits
    for it to fade out and release. Only the mix callback can see the envelope
    reach silence, so it performs that swap while holding `state.lock`; the
    main thread therefore never waits on the audio clock, and no thread copies
    or replaces a stream while the mix is reading it. */
struct music_request {
    std::shared_ptr<music_ring> stream;
    std::string path;
    float source_gain = 1.0f;
    float fade_seconds = music_fade_seconds;
};

/** The linear envelope applied on top of the music gain: `gain` walks toward
    `target` by `step` per output frame, so a fade ramps sample by sample
    instead of stepping once per block and clicking. */
struct music_fade {
    float gain = 0.0f;
    float target = 0.0f;
    float step = 0.0f;
};

/** Everything the device callback mixes; the audio class owns exactly one. */
struct audio_state {
    SDL_AudioStream *stream = nullptr;
    SDL_Mutex *lock = nullptr;
    std::deque<voice_channel> channels;
    std::array<float, 3> listener_position{};
    float listener_yaw = 0.0f;
    int listener_scene = -1;
    bool listener_indoor_echo = false;
    float music_volume = 0.05f;
    float voice_volume = 1.0f;
    voice_reverb reverb;
    std::vector<float> mix_buffer;
    music_playback music;
    music_request music_next;
    music_fade music_envelope;
    bool music_stopping = false;
    std::atomic<bool> music_end_flag{false};
    std::atomic<bool> music_fail_flag{false};
};

/** SDL device callback; userdata is the owning audio_state. */
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       int additional_amount, int total_amount);

/** Mixes the queued voices into an interleaved stereo buffer; the caller
    holds the lock. */
void mix_voices(audio_state &state, float *buffer, std::size_t frames);

/** Mixes the current music track into an interleaved stereo buffer; the caller
    holds the lock. This is also where a deferred switch or stop runs, because
    the fade it waits for only advances inside the mix. */
void mix_music(audio_state &state, float *buffer, std::size_t frames);

/** Appends one chunk to the speaker's newest utterance, or queues a new one;
    the caller must not hold the lock. `source_scene` is negative when the
    speaking player's scene is unknown. */
void append_voice(audio_state &state, std::uint32_t speaker,
                  std::uint32_t utterance, const clip &chunk,
                  const float source_position[3], bool last,
                  int source_scene = -1, bool source_indoor_echo = false);

void stop_voices(audio_state &state);

void set_voice_volume(audio_state &state, float volume);

/** Sets the listener pose used by every following mix frame. A negative
    `listener_scene` disables scene-based reverberation. */
void set_listener(audio_state &state, const float position[3], float yaw,
                  int listener_scene = -1, bool listener_indoor_echo = false);

void set_music_volume(audio_state &state, float volume);

/** Replaces the background track, fading the previous one out first and the
    new one in. A track that already plays with the same loop flag is left
    untouched. */
void play_music(audio_state &state, const std::string &path, float gain,
                bool loop, float fade_seconds = music_fade_seconds);

/** Fades the background track out and releases it, without latching the
    natural end of the track. */
void stop_music(audio_state &state, float fade_seconds = music_fade_seconds);

void set_music_loop(audio_state &state, bool loop);

/** True while a track is audible or waiting to fade in; a deliberate stop, a
    finished track and a failed decode report false. Reads the mixer state under
    its lock, so the mix callback may swap streams while a caller polls. */
bool music_active(audio_state &state);

/** Returns and clears the end-of-track latch set by the mix callback. */
bool take_music_ended(audio_state &state);

/** Returns and clears the decode-failure latch set by the mix callback. */
bool take_music_failed(audio_state &state);

} // namespace mano::engine::media::audio_detail
