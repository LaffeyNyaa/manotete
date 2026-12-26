#ifndef MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_INTERNAL_TYPES_H
#define MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::game::video {
/// The two source pixels and blend weight one output axis samples, clamped at
/// the edges so no out-of-range tap is ever read.
struct axis_tap {
    int first = 0;
    int second = 0;
    float blend = 0.0F;
};

/// One output axis's coordinate and the source extent it samples from.
struct axis_position {
    int coordinate;
    int extent;
};

/// The four source pixels one output pixel blends from.
struct channel_quad {
    std::uint8_t top_left;
    std::uint8_t top_right;
    std::uint8_t bottom_left;
    std::uint8_t bottom_right;
};

/// The horizontal and vertical weight between the two taps of each axis.
struct channel_blend {
    float x;
    float y;
};

/// One output row of the downscale and the source row width it reads through.
struct downscale_geometry {
    int source_width;
    int width;
    int y;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_INTERNAL_TYPES_H
