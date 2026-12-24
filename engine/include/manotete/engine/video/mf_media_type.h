#ifndef MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_H
#define MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_H

#include <memory>

#include <mfidl.h>

namespace manotete::engine::video::video_detail {
/// Frame geometry and rate an encoder negotiates into a media type.
struct video_mode {
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};

/// Builds the input and output media types the Media Foundation sink writer
/// needs for H.264 video and AAC audio.
class mf_media_type {
  public:
    mf_media_type();
    ~mf_media_type();

    mf_media_type(const mf_media_type &) = delete;
    mf_media_type &operator=(const mf_media_type &) = delete;
    mf_media_type(mf_media_type &&) = delete;
    mf_media_type &operator=(mf_media_type &&) = delete;

    [[nodiscard]] bool create_video(const GUID &subtype,
                                    const video_mode &mode);

    [[nodiscard]] bool create_video_input(const video_mode &mode);
    [[nodiscard]] bool create_audio_output();
    [[nodiscard]] bool create_audio_input();

    [[nodiscard]] bool set_uint32(REFGUID key, UINT32 value);
    [[nodiscard]] IMFMediaType *get() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_MEDIA_TYPE_H
