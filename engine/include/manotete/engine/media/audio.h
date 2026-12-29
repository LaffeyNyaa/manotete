#ifndef MANO_ENGINE_MEDIA_AUDIO_H
#define MANO_ENGINE_MEDIA_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/stereo_clip.h"

/// Reference RMS used for both music and voice loudness normalization.
#define MANO_AUDIO_REFERENCE_RMS 0.24F

/// Default crossfade for music, so every caller fades instead of cutting.
#define MANO_MUSIC_FADE_SECONDS 0.5F

/// Mixes voice clips in 3D space and plays them through the default device.
/// The mixer itself knows no game rule: which voice reaches which listener, how
/// far it carries and what it echoes all come from the installed rule. The
/// handle is opaque and owns the audio device, the mix lock and its sub-mixers.
typedef struct mano_audio mano_audio_t;

/// Creates the audio mixer and opens the default playback device. A device that
/// cannot be opened is logged and leaves the handle silent instead of failing.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_audio_destroy`.
/// @return OK, ERR_INVALID for a NULL `out`, or the mixer's creation status.
mano_status_t mano_audio_create(mano_audio_t **out);

/// Closes the device and releases `audio`; NULL is a no-op.
void mano_audio_destroy(mano_audio_t *audio);

void mano_audio_set_music_volume(mano_audio_t *audio, float volume);

void mano_audio_set_voice_volume(mano_audio_t *audio, float volume);

/// Installs the rule that turns each queued voice into gains and a reverb
/// send, replacing any previous one. An empty rule falls back to a centered
/// voice at the listener sent dry.
void mano_audio_set_rule(mano_audio_t *audio, mano_voice_rule_t rule);

/// Sets the listener pose, including the opaque context the rule reads, used
/// for every following mix frame.
void mano_audio_set_listener(mano_audio_t *audio,
                             const mano_voice_listener_t *listener);

/// Queues one chunk of `utterance` for `speaker` under `owner`. Chunks play in
/// arrival order, a speaker's utterances play one after another while
/// different speakers mix, and `last` or an empty chunk closes the utterance.
/// The first chunk of an utterance pins `source`.
/// @param out_chunk Borrowed chunk; may be empty when `last` is true.
/// @param out_source Borrowed source pose of the chunk.
/// @return OK, ERR_INVALID for a NULL argument, ERR_ALLOC, or the mixer's
/// status; a silent device accepts the call without queueing.
mano_status_t mano_audio_append_voice(mano_audio_t *audio, uint32_t speaker,
                                      uint32_t utterance,
                                      const mano_clip_t *chunk,
                                      const mano_voice_pose_t *source,
                                      bool last, const void *owner);

/// Plays one already-decoded clip centered from the listener at the Voice
/// volume, bypassing the installed rule entirely.
/// @return OK, ERR_INVALID for a NULL handle or chunk, ERR_ALLOC, or the
/// mixer's status; a silent device accepts the call without queueing.
mano_status_t mano_audio_append_dry_voice(mano_audio_t *audio,
                                          const mano_clip_t *chunk,
                                          const void *owner);

/// Stops the voices queued under `owner` and leaves every other owner's voices
/// sounding; a NULL owner stops every voice.
void mano_audio_stop_voices(mano_audio_t *audio, const void *owner);

/// Replaces background music; `gain` is the normalized source gain. Decoding
/// runs in the background and a track already playing is left untouched.
/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @return OK, ERR_INVALID for an empty path, or ERR_ALLOC.
mano_status_t mano_audio_play_music(mano_audio_t *audio, const char *path,
                                    size_t path_size, float gain, bool loop,
                                    float fade_seconds);

/// Fades the music out over `fade_seconds` and then releases it.
void mano_audio_stop_music(mano_audio_t *audio, float fade_seconds);

/// Changes looping without restarting the current track; turning looping on
/// for a track that already ended restarts it from the beginning.
/// @return OK, ERR_INVALID for a NULL handle, ERR_ALLOC, or the player's
/// status.
mano_status_t mano_audio_set_music_loop(mano_audio_t *audio, bool loop);

/// @return True once a non-looping track ended; clears the flag.
bool mano_audio_music_ended(mano_audio_t *audio);

/// @return True while a track is audible or waiting to fade in.
bool mano_audio_music_active(const mano_audio_t *audio);

/// @return True once a track could not be decoded; clears the flag.
bool mano_audio_music_failed(mano_audio_t *audio);

/// Decodes any supported file (WAV, OGG or MP3) to mono at its native rate.
/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @return The decoded clip on success; the caller owns `value`.
mano_clip_result_t mano_audio_decode(const char *path, size_t path_size);

/// Decodes any supported file to mono, resampling to `sample_rate` when it is
/// positive.
/// @param path Borrowed file path.
/// @param sample_rate Target rate, or zero to keep the native rate.
/// @return The decoded clip on success; the caller owns `value`.
mano_clip_result_t mano_audio_decode_at(const char *path, size_t path_size,
                                        int sample_rate);

/// Decodes an OGG file to interleaved stereo, resampling when `sample_rate` is
/// positive.
mano_stereo_clip_result_t mano_audio_decode_ogg_stereo(const char *path,
                                                       size_t path_size,
                                                       int sample_rate);

/// Computes the normalized gain of an OGG file without buffering samples.
mano_audio_float_result_t mano_audio_ogg_loudness_gain(const char *path,
                                                       size_t path_size);

/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @return Play time in seconds, or 0 when undetermined.
double mano_audio_music_length_seconds(const char *path, size_t path_size);

/// Decodes an MP3 file to interleaved stereo, resampling when `sample_rate` is
/// positive.
mano_stereo_clip_result_t mano_audio_decode_mp3_stereo(const char *path,
                                                       size_t path_size,
                                                       int sample_rate);

/// Encodes `source` as an interleaved-stereo OGG file.
/// @param path Borrowed destination path.
/// @param path_size Byte count of `path`.
/// @param source Borrowed stereo clip; must hold samples at a positive rate.
/// @return OK, ERR_INVALID, ERR_ALLOC, ERR_STATE when the encoder refuses, or
/// the write's status.
mano_status_t mano_audio_encode_ogg(const char *path, size_t path_size,
                                    const mano_stereo_clip_t *source,
                                    unsigned int serial);

/// Builds a mono clip from signed 16-bit samples on the -32768..32767 scale.
/// @param samples Borrowed samples; must not be NULL.
/// @param frame_count Number of samples; must be positive.
/// @param sample_rate Samples per second; must be positive.
/// @return The new clip on success; the caller owns `value`.
mano_clip_result_t mano_audio_from_pcm16(const int16_t *samples,
                                         size_t frame_count, int sample_rate);

/// Converts mono float samples on the -1..1 scale to signed 16-bit samples,
/// clamping to the full range; a NULL input or output is a no-op.
void mano_audio_to_pcm16(const float *samples, size_t count, int16_t *out);

/// Encodes `source` (`mono_pcm`) as an interleaved-stereo OGG file, mirroring
/// its single channel into both.
/// @return OK, ERR_INVALID for empty or invalid input, or the status of
/// `mano_audio_encode_ogg`.
mano_status_t mano_audio_encode_ogg_mono(const char *path, size_t path_size,
                                         const mano_mono_pcm_t *source,
                                         unsigned int serial);

#endif // MANO_ENGINE_MEDIA_AUDIO_H
