#ifndef MANOTETE_ENGINE_VIDEO_MF_SAMPLE_H
#define MANOTETE_ENGINE_VIDEO_MF_SAMPLE_H

#include <cstdint>
#include <memory>

#include <mfidl.h>
#include <mfreadwrite.h>

namespace manotete::engine::video::video_detail {
/// Timing and sink-stream details of one Media Foundation sample.
struct mf_sample_write {
    DWORD stream = 0;
    DWORD byte_count = 0;
    std::int64_t start = 0;
    std::int64_t duration = 0;
};

/// One locked Media Foundation buffer and the timed sample written from it.
class mf_sample {
  public:
    mf_sample();
    ~mf_sample();

    mf_sample(const mf_sample &) = delete;
    mf_sample &operator=(const mf_sample &) = delete;
    mf_sample(mf_sample &&) = delete;
    mf_sample &operator=(mf_sample &&) = delete;

    /// Allocates and locks `byte_count` bytes, returning them in `data`.
    /// @param byte_count Number of bytes to allocate.
    /// @param data Receives the locked buffer pointer on success.
    /// @return True when the buffer is locked and large enough.
    [[nodiscard]] bool lock(DWORD byte_count, BYTE *&data);

    /// Unlocks the buffer, wraps it in a timed sample and writes it to
    /// `writer`'s `request.stream`; `start` and `duration` are 100 ns ticks.
    /// @param writer Sink writer that receives the sample.
    /// @param request Stream index, valid byte length and presentation timing.
    /// @return True when the sample was written.
    [[nodiscard]] bool write(IMFSinkWriter *writer,
                             const mf_sample_write &request);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_SAMPLE_H
