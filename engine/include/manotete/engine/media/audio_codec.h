#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_music.h"

namespace manotete::engine::media::audio_detail {
class audio_codec {
  public:
    /// Decodes `path` to mono samples, forcing `target_rate` when positive.
    /// @param target_rate When positive, force this sample rate; leave
    /// `out_rate` null to ignore it.
    /// @return Decoded mono samples.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<float> decode_mp3(const std::string &path,
                                         int target_rate, int *out_rate);

    /// Writes interleaved stereo frames into `stream`, waiting while the ring
    /// is full and stopping when the stream is cancelled; returns the advanced
    /// write cursor.
    static std::uint64_t
    write_music_frames(const std::shared_ptr<music_ring> &stream,
                       std::span<const float> interleaved, std::uint64_t write);

    /// Marks `stream` as ended so the mixer stops waiting for more samples.
    static void end_music_stream(const std::shared_ptr<music_ring> &stream);

    /// Marks `stream` as failed and ended, so the mixer reports a decode
    /// failure instead of waiting for samples that never arrive.
    static void fail_music_stream(const std::shared_ptr<music_ring> &stream);

    /// Appends interleaved stereo frames built from one block of left and right
    /// channel planes, which must hold the same frame count.
    /// @throws std::bad_alloc when a container or string grows.
    static void append_interleaved_stereo(std::vector<float> &out,
                                          std::span<const float> left,
                                          std::span<const float> right);

    /// Resamples interleaved stereo `samples` to `target_rate` in place when
    /// the target is positive and updates `rate` to the rate the samples now
    /// hold.
    /// @throws std::bad_alloc when a container or string grows.
    static void resample_stereo_to(std::vector<float> &samples, int &rate,
                                   int target_rate);

    /// Fills `stream` from an MP3 file on the calling thread, with the same
    /// loop/cancel/backpressure semantics as stream_ogg_music.
    /// @throws std::bad_alloc when a container or string grows.
    static void stream_mp3_music(const std::shared_ptr<music_ring> &stream,
                                 const std::string &path);

    /// Decodes any supported music file (OGG or MP3) to interleaved stereo at
    /// `sample_rate`, or the native rate when `sample_rate` <= 0.
    /// @throws std::runtime_error on failure.
    static stereo_clip decode_music_stereo(const std::string &path,
                                           int sample_rate);

    /// Fills `stream` from `path` on the calling thread until the track ends,
    /// loops, or another thread cancels it.
    /// @throws std::bad_alloc when a container or string grows.
    static void stream_ogg_music(const std::shared_ptr<music_ring> &stream,
                                 const std::string &path);
};

inline constexpr auto append_interleaved_stereo =
    &audio_codec::append_interleaved_stereo;
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H
