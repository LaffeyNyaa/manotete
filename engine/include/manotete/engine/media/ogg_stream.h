#ifndef MANOTETE_ENGINE_MEDIA_OGG_STREAM_H
#define MANOTETE_ENGINE_MEDIA_OGG_STREAM_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <ogg/ogg.h>

namespace manotete::engine::media {
/// Owns one decoded OGG file so the open, format lookup and close cannot drift
/// apart between the length query and the two decoders.
class ogg_stream {
  public:
    /// @throws std::runtime_error carrying `path` when it cannot be read or
    /// opened.
    /// @throws std::bad_alloc when a container or string grows.
    explicit ogg_stream(const std::string &path);

    ~ogg_stream();

    ogg_stream(const ogg_stream &) = delete;
    ogg_stream &operator=(const ogg_stream &) = delete;
    ogg_stream(ogg_stream &&) = delete;
    ogg_stream &operator=(ogg_stream &&) = delete;

    /// Opens `path` without throwing, for callers that treat an unreadable
    /// track as a degraded state rather than an error.
    /// @throws std::bad_alloc when a container or string grows.
    static std::unique_ptr<ogg_stream> open_or_null(const std::string &path);

    /// @return Channel count of the first logical stream, or 0 when the file
    /// holds none.
    [[nodiscard]] int channels() const;

    /// @return Sample rate of the first logical stream, or 0 when the file
    /// holds none.
    [[nodiscard]] int sample_rate() const;

    /// @return Length of the first logical stream in PCM frames, or -1 when
    /// unknown.
    [[nodiscard]] std::int64_t frame_count();

    /// Decodes up to `frames` frames and hands back the library's channel
    /// planes, which stay valid until the next read.
    /// @return Frames decoded, 0 at the end of the stream, or -1 on failure.
    long read(float **&planes, int frames);

    /// @return True when the stream rewound to its first frame.
    bool rewind();

  private:
    static std::size_t read_ogg_memory(void *destination, std::size_t size,
                                       std::size_t count, void *source);

    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    static int seek_ogg_memory(void *source, ogg_int64_t offset, int whence);

    static int close_ogg_memory(void *source);
    static long tell_ogg_memory(void *source);
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_OGG_STREAM_H
