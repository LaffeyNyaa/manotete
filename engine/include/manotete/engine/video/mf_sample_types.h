#ifndef MANO_ENGINE_VIDEO_MF_SAMPLE_TYPES_H
#define MANO_ENGINE_VIDEO_MF_SAMPLE_TYPES_H

#if defined(_WIN32)

#include <stdint.h>

#include <mfidl.h>

/// Timing and sink-stream details of one Media Foundation sample. `start` and
/// `duration` are 100 ns ticks.
typedef struct mano_mf_sample_request {
    DWORD stream;
    DWORD byte_count;
    int64_t start;
    int64_t duration;
} mano_mf_sample_request_t;

#endif

#endif // MANO_ENGINE_VIDEO_MF_SAMPLE_TYPES_H
