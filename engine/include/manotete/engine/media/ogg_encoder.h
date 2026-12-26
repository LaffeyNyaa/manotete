#ifndef MANOTETE_ENGINE_MEDIA_OGG_ENCODER_H
#define MANOTETE_ENGINE_MEDIA_OGG_ENCODER_H

#include <memory>
#include <vector>

#include "manotete/engine/media/stereo_clip.h"

namespace manotete::engine::media::detail {
/// The writing half of the OGG codec: it brings up one stereo VBR encode,
/// feeds a clip through it and appends the pages it produces, releasing the
/// codec objects in the reverse order they came up.
class ogg_encoder {
  public:
    /// Brings up a stereo VBR encoder for this clip.
    /// @throws std::runtime_error naming the stage that refused.
    /// @throws std::bad_alloc when a container or string grows.
    ogg_encoder(const stereo_clip &source, unsigned int serial);

    ~ogg_encoder();

    ogg_encoder(const ogg_encoder &) = delete;
    ogg_encoder &operator=(const ogg_encoder &) = delete;
    ogg_encoder(ogg_encoder &&) = delete;
    ogg_encoder &operator=(ogg_encoder &&) = delete;

    /// Emits the identification, comment and setup packets as leading pages.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void write_headers(std::vector<unsigned char> &output);

    /// Feeds the whole clip through the analyser, emitting pages as they fill.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void write_pcm(const stereo_clip &source,
                   std::vector<unsigned char> &output);

    /// Closes the analyser and emits the trailing pages.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    void finish(std::vector<unsigned char> &output);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media::detail

#endif // MANOTETE_ENGINE_MEDIA_OGG_ENCODER_H
