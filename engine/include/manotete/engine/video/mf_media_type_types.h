#ifndef MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H
#define MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H

namespace manotete::engine::video::video_detail {
/// Frame geometry and rate an encoder negotiates into a media type.
struct video_mode {
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_TYPES_H
