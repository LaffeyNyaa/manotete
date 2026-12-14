#ifndef MANOTETE_ENGINE_MEDIA_IMAGE_H
#define MANOTETE_ENGINE_MEDIA_IMAGE_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace manotete::engine::media {
/** A decoded RGBA8 image in CPU memory. */
struct image {
    std::vector<std::uint8_t> pixels;
    int width = 0;
    int height = 0;

    /** Loads an image file (WebP or any stb_image format); nullopt on failure.
     */
    static std::optional<image> load(const std::string &path);

    /** Decodes an image from memory (WebP or any stb_image format). */
    static std::optional<image> decode(const std::uint8_t *data,
                                       std::size_t size);

    /** Encodes and writes a lossy WebP file; false on failure. */
    [[nodiscard]] bool save_webp(const std::string &path, float quality) const;

    /** Scales the image so it fits within max_long_edge, preserving aspect. */
    bool scale_to_fit(int max_long_edge);

    /** Scales the image to a square of side size, ignoring the original
        aspect. */
    bool scale_to_square(int size);

    /** Multiplies RGB by alpha in place, for upload into the premultiplied UI
        pipeline. Decoded images are straight alpha. */
    void premultiply_alpha();
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_IMAGE_H
