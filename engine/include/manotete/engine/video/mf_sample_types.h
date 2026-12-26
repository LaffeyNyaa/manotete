#ifndef MANOTETE_ENGINE_VIDEO_MF_SAMPLE_TYPES_H
#define MANOTETE_ENGINE_VIDEO_MF_SAMPLE_TYPES_H

#include <cstdint>

#include <mfidl.h>

namespace manotete::engine::video::video_detail {
/// Timing and sink-stream details of one Media Foundation sample.
struct mf_sample_write {
    DWORD stream = 0;
    DWORD byte_count = 0;
    std::int64_t start = 0;
    std::int64_t duration = 0;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_SAMPLE_TYPES_H
