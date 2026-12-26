#include "manotete/engine/media/image_resizer.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <stb_image_resize2.h>

namespace manotete::engine::media::detail {
std::optional<std::vector<std::uint8_t>>
image_resizer::resample(const std::vector<std::uint8_t> &source,
                        const image_extent &source_extent,
                        const image_extent &target_extent) {
    assert(source_extent.width > 0 && source_extent.height > 0 &&
           target_extent.width > 0 && target_extent.height > 0);

    const std::size_t source_bytes =
        static_cast<std::size_t>(source_extent.width) *
        static_cast<std::size_t>(source_extent.height) * 4U;

    if (source.size() != source_bytes) {
        return std::nullopt;
    }

    const std::size_t target_bytes =
        static_cast<std::size_t>(target_extent.width) *
        static_cast<std::size_t>(target_extent.height) * 4U;

    std::vector<std::uint8_t> target(target_bytes);

    void *const resized =
        stbir_resize(source.data(), source_extent.width, source_extent.height,
                     0, target.data(), target_extent.width,
                     target_extent.height, 0, STBIR_4CHANNEL, STBIR_TYPE_UINT8,
                     STBIR_EDGE_CLAMP, STBIR_FILTER_TRIANGLE);

    if (resized == nullptr) {
        return std::nullopt;
    }

    return target;
}

bool image_resizer::resize(image &target, const image_extent &extent) {
    const int width = extent.width;
    const int height = extent.height;

    if (target.pixels.empty() || width <= 0 || height <= 0) {
        return false;
    }

    if (width == target.width && height == target.height) {
        return true;
    }

    std::optional<std::vector<std::uint8_t>> resized =
        resample(target.pixels,
                 {.width = target.width, .height = target.height}, extent);

    if (!resized) {
        return false;
    }

    target.pixels = std::move(*resized);
    target.width = width;
    target.height = height;
    return true;
}
} // namespace manotete::engine::media::detail
