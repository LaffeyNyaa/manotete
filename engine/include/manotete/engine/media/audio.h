#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manotete::engine::media {
/** Maximum distance in metres at which a player's voice is audible. */
inline constexpr float voice_max_distance = 5.0f;

/** Vertical distance in metres between the scenes' floors. It matches the
    game's scene floor spacing so the engine can sort a voice and its listener
    into floors on its own; a ceiling blocks speech completely. */
inline constexpr float voice_floor_height = 3.0f;

/** Whether a ceiling separates the two positions, which makes the voice
    inaudible for that listener. The engine keeps its own copy of the rule
    because it cannot include the game's headers. */
bool voice_floor_blocked(const std::array<float, 3> &source_position,
                         const std::array<float, 3> &listener_position);

/** A decoded mono audio clip; samples run at sample_rate. */
struct clip {
    std::vector<float> samples;
    int sample_rate = 0;

    std::size_t frame_count() const { return samples.size(); }
};

/** Throws std::runtime_error when the file cannot be decoded. */
clip decode(const std::string &path);

/** Decodes `path` to mono samples; when `sample_rate` is positive the result
    is resampled to that rate. Throws std::runtime_error when the file cannot
    be decoded. */
clip decode(const std::string &path, int sample_rate);

/** A decoded stereo clip; samples are interleaved left, right. */
struct stereo_clip {
    std::vector<float> samples;
    int sample_rate = 0;

    std::size_t frame_count() const { return samples.size() / 2U; }
};

/** Decodes an OGG file to interleaved stereo, resampled to `sample_rate` when
    positive. Throws std::runtime_error on failure. */
stereo_clip decode_ogg_stereo(const std::string &path, int sample_rate);

/** Computes the normalized gain of an OGG file without buffering its samples.
    Throws std::runtime_error on failure. */
float ogg_loudness_gain(const std::string &path);

/** The play time of an OGG music file in seconds, or zero when it cannot be
    determined. Only the stream headers are read, so a caller that needs to know
    how long a track lasts does not decode it. Map music is always stored as
    OGG, which is why no other container is read here. */
double music_length_seconds(const std::string &path);

/** Decodes an MP3 file to interleaved stereo for format conversion, resampled
    to `sample_rate` when positive. Throws std::runtime_error on failure. */
stereo_clip decode_mp3_stereo(const std::string &path, int sample_rate);

/** Encodes a decoded stereo clip to an OGG file at Vorbis VBR quality 4.
    `serial` numbers the OGG logical stream: libogg only requires a serial to be
    unique inside one logical stream, so the caller passes a nonzero value and
    the engine keeps no process-wide counter, which would make the written bytes
    depend on how many files the process encoded before; a file that holds one
    stream passes `1`. Throws std::runtime_error on failure. */
void encode_ogg(const std::string &path, const stereo_clip &source,
                unsigned int serial);

/** Reference RMS used for both music and voice loudness normalization. */
inline constexpr float audio_reference_rms = 0.24f;

/** Applies the same clamped Music volume to a track's source gain in live
    playback and video export. */
float music_playback_gain(float source_gain, float volume);

/** Default crossfade for music, so every caller fades instead of cutting. */
inline constexpr float music_fade_seconds = 0.5f;

/** Returns the gain that maps the RMS of `samples` to audio_reference_rms,
    clamped to [0.30, 16.0]; returns 1.0 for silence. */
float loudness_gain(const float *samples, std::size_t count);

/** Throws std::runtime_error for empty or invalid input. */
clip from_pcm16(const std::int16_t *samples, std::size_t frame_count,
                int sample_rate);

/** Quantizes decoded mono float samples to 16-bit integers, the form the
    room's voice chunks carry; values outside [-1, 1] clip at full scale. */
void to_pcm16(const float *samples, std::size_t count, std::int16_t *out);

/** Quantizes a decoded clip to mono 16-bit samples, the form the room's voice
    chunks and recordings carry; an empty clip yields no samples. */
std::vector<std::int16_t> to_pcm16(const clip &source);

/** Encodes `frame_count` mono samples to an MP3 file at 128 kbps. Throws
    std::runtime_error when encoding or writing fails. */
void encode_mp3(const std::string &path, const float *samples,
                std::size_t frame_count, int sample_rate);

/** Left and right channel gains for one voice source. */
struct voice_gains {
    float left = 0.0f;
    float right = 0.0f;
};

/** Where a listener stands and which way it faces. The two travel together to
    every spatial gain computation, and bundling them keeps a yaw from ever
    being passed where a position coordinate belongs. */
struct voice_listener {
    std::array<float, 3> position = {};
    float yaw = 0.0f;
};

/** Computes stereo gains for a voice source in 3D space. A source and a
    listener separated by a floor return zero gains in both ears. */
voice_gains compute_voice_gains(const std::array<float, 3> &source_position,
                                const voice_listener &listener, float volume);

/** Mixes voice clips in 3D space and plays them through the default device. */
class audio {
  public:
    audio();
    ~audio();
    audio(const audio &) = delete;
    audio &operator=(const audio &) = delete;

    void set_music_volume(float volume);
    void set_voice_volume(float volume);

    /** Sets the listener pose used for voice attenuation and the scene that
        decides voice reverberation. A negative `listener_scene` is an unknown
        local scene and disables reverberation. */
    void set_listener(const voice_listener &listener, int listener_scene = -1,
                      bool listener_indoor_echo = false);

    /** Queues one chunk of `utterance` for `speaker` under `owner`. Chunks play
        in arrival order, a speaker's utterances play one after another while
        different speakers mix, and `last` or an empty chunk closes the
        utterance. A voice from another scene is heard through a wall;
        `source_indoor_echo` keeps that muffle and adds the source scene's
        indoor reverb. Only the token that queued a voice may stop it, so a
        teardown never silences another owner's voice. */
    void append_voice(std::uint32_t speaker, std::uint32_t utterance,
                      const clip &chunk, const float source_position[3],
                      bool last, int source_scene, bool source_indoor_echo,
                      const void *owner);

    /** Plays one already-decoded clip centered from the listener at the Voice
        volume, without distance, floor or indoor echo. The history panel uses
        it so a stored utterance sounds the same wherever the listener stands;
        `owner` keeps the clip apart from the room's spatial voices, so stopping
        it never silences them. */
    void append_dry_voice(const clip &chunk, const void *owner);

    /** Stops the voices queued under `owner` and leaves every other owner's
        voices sounding, so a teardown never silences what it did not start. A
        null owner stops every voice and belongs only to tearing the audio
        device down. */
    void stop_voices(const void *owner);

    /** Replaces background music; `gain` is the normalized source gain.
       Decoding runs in the background, a track already playing is left
       untouched, and any other track fades out before the new one fades in. */
    void play_music(const std::string &path, float gain, bool loop,
                    float fade_seconds = music_fade_seconds);

    /** Fades the music out over `fade_seconds` and then releases it; a
        deliberate stop never reports `music_ended`. */
    void stop_music(float fade_seconds = music_fade_seconds);

    /** Changes looping without restarting the current track. Turning looping on
        for a track that already ended restarts it from the beginning. */
    void set_music_loop(bool loop);

    /** True once a non-looping track reached its end; clears the flag. */
    bool music_ended();

    /** True while a track is audible or waiting to fade in. Read under the
       mixer lock, so a caller may poll it every frame to notice a track stopped
       from elsewhere. */
    bool music_active() const;

    /** True once a track could not be decoded; clears the flag. */
    bool music_failed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media
