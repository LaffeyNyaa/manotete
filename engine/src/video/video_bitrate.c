#include "manotete/engine/video/video_bitrate.h"

#include <stdint.h>

#include "manotete/engine/video/video_bitrate_types.h"

uint32_t mano_bitrate(mano_profile_t profile) {
    const int64_t pixels_per_second =
        (int64_t)profile.width * profile.height * profile.frame_rate;

    const int64_t target = pixels_per_second / 10;

    if (target < MANO_MIN_BITRATE) {
        return (uint32_t)MANO_MIN_BITRATE;
    }

    if (target > MANO_MAX_BITRATE) {
        return (uint32_t)MANO_MAX_BITRATE;
    }

    return (uint32_t)target;
}
