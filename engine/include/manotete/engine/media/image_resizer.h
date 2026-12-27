#ifndef MANOTETE_ENGINE_MEDIA_IMAGE_RESIZER_H
#define MANOTETE_ENGINE_MEDIA_IMAGE_RESIZER_H

#include <cstdint>
#include <optional>
#include <vector>

#include "manotete/engine/media/image.h"

namespace manotete::engine::media {
/// Resamples whole RGBA8 surfaces through stb's resizer.
struct image_resizer {
    /// A pixel area's width and height; one POD because four bare ints in a row
    /// let a caller hand width where height belongs.
    struct image_extent {
        int width = 0;
        int height = 0;
    };

    /// Resamples a whole RGBA8 surface through stb's resizer.
    ///
    /// `STBIR_FILTER_TRIANGLE` is the bilinear kernel of that header: on
    /// upsampling it weights the two texels a target index straddles exactly
    /// like the 2x2 tap this replaced, and on downsampling it widens to the
    /// source footprint instead of reading past it, so a shrink averages every
    /// texel it covers.
    ///
    /// The layout stays `STBIR_4CHANNEL` rather than `STBIR_RGBA`: only an
    /// alpha-aware layout makes stb weight colour by alpha, and these are
    /// straight alpha texels whose four channels interpolate independently.
    /// `STBIR_TYPE_UINT8` keeps the stored sRGB bytes as they are, and a
    /// clamped edge repeats the outermost texel of a row or column.
    /// @param source Pixels of the source surface, four bytes per texel.
    /// @param source_extent Extent those pixels describe; both sides positive.
    /// @param target_extent Extent to resample to; both sides positive.
    /// @return The resampled surface, or nullopt when the source buffer does
    /// not hold that extent or stb rejects the request.
    /// @throws std::bad_alloc when the target buffer cannot be allocated.
    static std::optional<std::vector<std::uint8_t>>
    resample(const std::vector<std::uint8_t> &source,
             const image_extent &source_extent,
             const image_extent &target_extent);

    /// Rescales `target` in place to `extent`, leaving it untouched when the
    /// resample fails.
    /// @param target Image to rescale; must already hold pixels.
    /// @param extent Extent to rescale to; both sides positive.
    /// @return False when `target` has no pixels, the extent is not positive,
    /// or the resample fails.
    /// @throws std::bad_alloc when the resampled buffer cannot be allocated.
    static bool resize(image &target, const image_extent &extent);
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_IMAGE_RESIZER_H
