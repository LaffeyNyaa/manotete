#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"

namespace manotete::engine::media::audio_detail {
struct audio_state;

inline constexpr std::size_t music_ring_frames = 65536;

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
    float source_gain = 1.0F;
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
    float source_gain = 1.0F;
    float fade_seconds = music_fade_seconds;
};

/** The linear envelope applied on top of the music gain: `gain` walks toward
    `target` by `step` per output frame, so a fade ramps sample by sample
    instead of stepping once per block and clicking. */
struct music_fade {
    float gain = 0.0F;
    float target = 0.0F;
    float step = 0.0F;
};

/** Mixes the current music track into an interleaved stereo buffer; the caller
    holds the lock. This is also where a deferred switch or stop runs, because
    the fade it waits for only advances inside the mix. */
void mix_music(audio_state &state, float *buffer, std::size_t frames);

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
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H
