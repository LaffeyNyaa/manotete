#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mano::engine::media {

/** Maximum distance in metres at which a player's voice is audible. */
inline constexpr float voice_max_distance = 5.0f;

/** Vertical distance in metres between the scenes' floors. It matches the
    game's scene floor spacing so the engine can sort a voice and its listener
    into floors on its own; a ceiling blocks speech completely, so a voice
    never carries between floors, neither upward nor downward. */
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

/** Encodes interleaved stereo samples to an OGG file at Vorbis VBR quality 4.
    `frame_count` counts stereo frames, not floats. Throws std::runtime_error
    on failure. */
void encode_ogg(const std::string &path, const float *samples,
                std::size_t frame_count, int sample_rate);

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

/** Throws std::runtime_error on invalid input. */
clip from_pcm16(const std::int16_t *samples, std::size_t frame_count,
                int sample_rate);

/** Encodes `frame_count` mono samples to an MP3 file at 128 kbps. Throws
    std::runtime_error when encoding or writing fails. */
void encode_mp3(const std::string &path, const float *samples,
                std::size_t frame_count, int sample_rate);

/** Left and right channel gains for one voice source. */
struct voice_gains {
    float left = 0.0f;
    float right = 0.0f;
};

/** Computes stereo gains for a voice source in 3D space. A source and a
    listener separated by a floor return zero gains in both ears. */
voice_gains compute_voice_gains(const std::array<float, 3> &source_position,
                                const std::array<float, 3> &listener_position,
                                float listener_yaw, float volume);

/** Mixes voice clips in 3D space and plays them through the default device. */
class audio {
  public:
    audio();
    ~audio();
    audio(const audio &) = delete;
    audio &operator=(const audio &) = delete;

    void set_music_volume(float volume);
    void set_voice_volume(float volume);

    /** Sets the listener's 3D position, heading and scene for spatial
        attenuation and voice reverberation. `listener_scene` is negative when
        the local player's scene is unknown, which disables reverberation;
        `listener_indoor_echo` is the indoor echo flag of the scene the
        listener is in. */
    void set_listener(const float position[3], float yaw,
                      int listener_scene = -1,
                      bool listener_indoor_echo = false);

    /** Appends one chunk of `utterance` to the speech queue of `speaker`.
        Chunks of one utterance play back seamlessly in arrival order, and a
        speaker's utterances play one after another; utterances of different
        speakers play together. `last` closes the utterance so its queue can
        move on. An empty chunk only closes the utterance. `source_scene` is
        the speaking player's scene, or negative when unknown; a voice whose
        scene differs from the listener's is heard through a wall, and a voice
        in the listener's echoed scene gets the indoor echo. When
        `source_indoor_echo` is set, a voice heard through a wall keeps that
        muffling and gains the source scene's indoor reverb on top of it. */
    void append_voice(std::uint32_t speaker, std::uint32_t utterance,
                      const clip &chunk, const float source_position[3],
                      bool last, int source_scene = -1,
                      bool source_indoor_echo = false);

    void stop_voices();

    /** Replaces background music. `gain` is the normalized source gain;
        `loop` replays the same track forever. Decoding runs in the background
        and playback begins when the first samples are ready. A track that is
        already playing is left untouched; any other track fades out over
        `fade_seconds` and the new one then fades in, so switching never cuts
        the sound. */
    void play_music(const std::string &path, float gain, bool loop,
                    float fade_seconds = music_fade_seconds);

    /** Fades the music out over `fade_seconds` and then releases it; a
        deliberate stop never reports `music_ended`. */
    void stop_music(float fade_seconds = music_fade_seconds);

    /** Changes looping without restarting the current track, so a scene change
        to the same music never interrupts playback. Turning looping on for a
        track that already ended restarts it from the beginning with a fade-in.
     */
    void set_music_loop(bool loop);

    /** True once a non-looping track reached its end; clears the flag. */
    bool music_ended();

    /** True while a track is audible or waiting to fade in after a switch, and
        false when nothing plays: never started, deliberately stopped, finished
        or failed. The mixer state is read under its lock, so a caller may poll
        this every frame to notice that its track was stopped from elsewhere and
        start it again. */
    bool music_active() const;

    /** True once a track could not be decoded; clears the flag. */
    bool music_failed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::engine::media
