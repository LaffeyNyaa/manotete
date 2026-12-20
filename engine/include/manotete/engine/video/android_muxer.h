#ifndef MANOTETE_ENGINE_VIDEO_ANDROID_MUXER_H
#define MANOTETE_ENGINE_VIDEO_ANDROID_MUXER_H

#include <cstdint>
#include <memory>
#include <string>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

namespace manotete::engine::video::video_detail {
/// The MP4 muxer and output file behind the Android encoder. The encoder feeds
/// it encoded packets, while it owns the temporary-file dance a content URI
/// target needs, so codec handling and file output stay separate.
class android_muxer {
  public:
    android_muxer();
    ~android_muxer();

    android_muxer(const android_muxer &) = delete;
    android_muxer &operator=(const android_muxer &) = delete;
    android_muxer(android_muxer &&) = delete;
    android_muxer &operator=(android_muxer &&) = delete;

    /// Opens the output path or content URI; a failure leaves nothing to
    /// release and removes any partial file.
    bool open(const std::string &target);

    [[nodiscard]] bool has_track(bool video) const;

    /// Adds the codec's output format as one track and takes ownership of the
    /// format.
    bool add_track(bool video, AMediaFormat *format);

    /// Starts the file once both tracks exist, or once `require_both` is false
    /// and any track does.
    bool ensure_started(bool require_both);

    [[nodiscard]] bool started() const;

    /// Writes one encoded packet, holding it until the muxer starts.
    bool write(bool video, const std::uint8_t *data,
               const AMediaCodecBufferInfo &info);

    /// Stops and closes the file, publishing a content URI's temporary file to
    /// its target; false when anything could not be finalized.
    bool finish();

    /// Releases the muxer and removes the partial file.
    void abort();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_ANDROID_MUXER_H
