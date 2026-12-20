#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "manotete/engine/media/voice_reverb.h"

namespace manotete::engine::media {
/// A decoded mono audio clip; samples run at sample_rate.
struct clip {
    std::vector<float> samples;
    int sample_rate = 0;

    [[nodiscard]] std::size_t frame_count() const { return samples.size(); }
};

/// Throws std::runtime_error when the file cannot be decoded.
clip decode(const std::string &path);

/// Decodes `path` to mono samples; when `sample_rate` is positive the result
/// is resampled to that rate. Throws std::runtime_error when the file cannot
/// be decoded.
clip decode(const std::string &path, int sample_rate);

/// A decoded stereo clip; samples are interleaved left, right.
struct stereo_clip {
    std::vector<float> samples;
    int sample_rate = 0;

    [[nodiscard]] std::size_t frame_count() const {
        return samples.size() / 2U;
    }
};

/// Decodes an OGG file to interleaved stereo, resampled to `sample_rate` when
/// positive. Throws std::runtime_error on failure.
stereo_clip decode_ogg_stereo(const std::string &path, int sample_rate);

/// Computes the normalized gain of an OGG file without buffering its samples.
/// Throws std::runtime_error on failure.
float ogg_loudness_gain(const std::string &path);

/// The play time of a music file in seconds, or zero when it cannot be
/// determined. OGG answers from its stream headers; a legacy MP3 is decoded to
/// count its frames, because dr_mp3 exposes no header-only length.
double music_length_seconds(const std::string &path);

/// Decodes an MP3 file to interleaved stereo for format conversion, resampled
/// to `sample_rate` when positive. Throws std::runtime_error on failure.
stereo_clip decode_mp3_stereo(const std::string &path, int sample_rate);

/// Encodes a decoded stereo clip to an OGG file at Vorbis VBR quality 4.
/// `serial` numbers the OGG logical stream: libogg only requires a serial to be
/// unique inside one logical stream, so the caller passes a nonzero value and
/// the engine keeps no process-wide counter, which would make the written bytes
/// depend on how many files the process encoded before; a file that holds one
/// stream passes `1`. Throws std::runtime_error on failure.
void encode_ogg(const std::string &path, const stereo_clip &source,
                unsigned int serial);

/// Reference RMS used for both music and voice loudness normalization.
inline constexpr float audio_reference_rms = 0.24F;

/// Applies the same clamped Music volume to a track's source gain in live
/// playback and video export.
float music_playback_gain(float source_gain, float volume);

/// Default crossfade for music, so every caller fades instead of cutting.
inline constexpr float music_fade_seconds = 0.5F;

/// Returns the gain that maps the RMS of `samples` to audio_reference_rms,
/// clamped to [0.30, 16.0]; returns 1.0 for silence.
float loudness_gain(const float *samples, std::size_t count);

/// Throws std::runtime_error for empty or invalid input.
clip from_pcm16(const std::int16_t *samples, std::size_t frame_count,
                int sample_rate);

/// Quantizes decoded mono float samples to 16-bit integers, the form the
/// room's voice chunks carry; values outside [-1, 1] clip at full scale.
void to_pcm16(const float *samples, std::size_t count, std::int16_t *out);

/// Quantizes a decoded clip to mono 16-bit samples, the form the room's voice
/// chunks and recordings carry; an empty clip yields no samples.
std::vector<std::int16_t> to_pcm16(const clip &source);

/// Borrowed mono samples and their rate; bundling them keeps a frame count
/// from being passed where a sample rate belongs.
struct mono_pcm {
    std::span<const float> samples;
    int sample_rate = 0;
};

/// Encodes `source` as an interleaved-stereo OGG file; `serial` must be nonzero
/// and stable for a given file. Throws std::runtime_error on failure.
void encode_ogg_mono(const std::string &path, const mono_pcm &source,
                     unsigned int serial);

/// Left and right channel gains for one voice source.
struct voice_gains {
    float left = 0.0F;
    float right = 0.0F;
};

/// Where a listener stands and which way it faces. The two travel together to
/// every spatial gain computation, and bundling them keeps a yaw from ever
/// being passed where a position coordinate belongs. `context` is an opaque
/// token: the mixer never reads it, it only hands it back to the voice rule, so
/// a caller can carry whatever extra facts its own rule needs without the mixer
/// naming them.
struct voice_listener {
    std::array<float, 3> position = {};
    float yaw = 0.0F;
    std::uint64_t context = 0;
};

/// Where one voice source stands, beside the same opaque token a listener
/// carries, so source and listener reach the rule with equal footing.
struct voice_pose {
    std::array<float, 3> position = {};
    std::uint64_t context = 0;
};

/// What one voice should sound like to one listener: its stereo gains and the
/// reverberation unit it is sent to.
struct voice_acoustics {
    voice_gains gains;
    reverb_send send = reverb_send::Dry;
};

/// The audible rule of one utterance, asked once per mix frame for every voice
/// the mixer holds. Gains are the rule's at unit voice volume; the mixer scales
/// them by its own Voice volume, so a volume change never reruns the rule.
///
/// Runs on the mix thread with the mixer lock held, so it must be a pure
/// function of its two arguments: it may not read game or global state, take
/// the mixer again, allocate slowly or block.
using voice_rule = std::function<voice_acoustics(
    const voice_pose &source, const voice_listener &listener)>;

/// Mixes voice clips in 3D space and plays them through the default device.
/// The mixer itself knows no game rule: which voice reaches which listener, how
/// far it carries and what it echoes through all come from `set_rule`.
class audio {
  public:
    audio();
    ~audio();
    audio(const audio &) = delete;
    audio &operator=(const audio &) = delete;
    audio(audio &&) = delete;
    audio &operator=(audio &&) = delete;

    void set_music_volume(float volume);
    void set_voice_volume(float volume);

    /// Installs the rule that turns each queued voice into gains and a reverb
    /// send, replacing any previous one. Takes the mixer lock, so a rule may be
    /// swapped while voices sound. An empty rule falls back to a centered voice
    /// at the listener sent dry, which keeps a caller that installs no rule
    /// audible instead of silent.
    void set_rule(voice_rule rule);

    /// Sets the listener pose, including the opaque context the rule reads,
    /// used for every following mix frame.
    void set_listener(const voice_listener &listener);

    /// Queues one chunk of `utterance` for `speaker` under `owner`. Chunks play
    /// in arrival order, a speaker's utterances play one after another while
    /// different speakers mix, and `last` or an empty chunk closes the
    /// utterance. The first chunk of an utterance pins `source`, so every later
    /// chunk of it keeps sounding from where it started even if the speaker has
    /// moved on. Only the token that queued a voice may stop it, so a teardown
    /// never silences another owner's voice.
    void append_voice(std::uint32_t speaker, std::uint32_t utterance,
                      const clip &chunk, const voice_pose &source, bool last,
                      const void *owner);

    /// Plays one already-decoded clip centered from the listener at the Voice
    /// volume, bypassing the installed rule entirely. The history panel uses
    /// it so a stored utterance sounds the same wherever the listener stands;
    /// `owner` keeps the clip apart from the room's spatial voices, so stopping
    /// it never silences them.
    void append_dry_voice(const clip &chunk, const void *owner);

    /// Stops the voices queued under `owner` and leaves every other owner's
    /// voices sounding, so a teardown never silences what it did not start. A
    /// null owner stops every voice and belongs only to tearing the audio
    /// device down.
    void stop_voices(const void *owner);

    /// Replaces background music; `gain` is the normalized source gain.
    /// Decoding runs in the background, a track already playing is left
    /// untouched, and any other track fades out before the new one fades in.
    void play_music(const std::string &path, float gain, bool loop,
                    float fade_seconds = music_fade_seconds);

    /// Fades the music out over `fade_seconds` and then releases it; a
    /// deliberate stop never reports `music_ended`.
    void stop_music(float fade_seconds = music_fade_seconds);

    /// Changes looping without restarting the current track. Turning looping on
    /// for a track that already ended restarts it from the beginning.
    void set_music_loop(bool loop);

    /// True once a non-looping track reached its end; clears the flag.
    bool music_ended();

    /// True while a track is audible or waiting to fade in. Read under the
    /// mixer lock, so a caller may poll it every frame to notice a track
    /// stopped from elsewhere.
    [[nodiscard]] bool music_active() const;

    /// True once a track could not be decoded; clears the flag.
    bool music_failed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_H
