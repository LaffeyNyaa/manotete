#ifndef MANOTETE_ENGINE_UI_SDF_FIELD_H
#define MANOTETE_ENGINE_UI_SDF_FIELD_H

#include <cstdint>
#include <span>
#include <vector>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// A distance field of one glyph image: the outline sits at the middle byte and
/// the distance falls to zero `spread` texels away from it on either side.
struct distance_field {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> texels;
};

/// Builds an 8-bit field from an 8-bit coverage bitmap, one byte per texel;
/// `spread` is how many texels of space on each side the field describes.
/// @throws std::bad_alloc when a container or string grows.
distance_field build_distance_field(std::span<const std::uint8_t> coverage,
                                    const pixel_extent &texels, int spread);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SDF_FIELD_H
