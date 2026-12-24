#ifndef MANOTETE_ENGINE_MEDIA_IMAGE_H
#define MANOTETE_ENGINE_MEDIA_IMAGE_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace manotete::engine::media {
/// A decoded RGBA8 image in CPU memory.
struct image {
    std::vector<std::uint8_t> pixels;
    int width = 0;
    int height = 0;

    /// @return Decoded image, or nullopt when the file cannot be read or
    /// decoded.
    static std::optional<image> load(const std::string &path);

    /// Decodes an image from memory (WebP or any stb_image format).
    /// @return Decoded image, or nullopt when the bytes are not a supported
    /// image.
    static std::optional<image> decode(const std::uint8_t *data,
                                       std::size_t size);

    /// Encodes and writes a lossy WebP file; false on failure.
    /// @param quality WebP quality setting.
    /// @return False when the file cannot be written.
    [[nodiscard]] bool save_webp(const std::string &path, float quality) const;

    /// Scales the image so it fits within max_long_edge, preserving aspect.
    /// @param max_long_edge Maximum length of the longer side.
    /// @return False when scaling fails.
    /// @throws std::bad_alloc when a container or string grows.
    bool scale_to_fit(int max_long_edge);

    /// @param size Side length of the output square.
    /// @return False when scaling fails.
    /// @throws std::bad_alloc when a container or string grows.
    bool scale_to_square(int size);

    /// Multiplies RGB by alpha in place, for upload into the premultiplied UI
    /// pipeline. Decoded images are straight alpha.
    void premultiply_alpha();
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_IMAGE_H
