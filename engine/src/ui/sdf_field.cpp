#include "manotete/engine/ui/sdf_field.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "manotete/engine/ui/distance_transform.h"

namespace manotete::engine::ui {
distance_field
build_distance_field(const std::span<const std::uint8_t> coverage,
                     const pixel_extent &texels, int spread) {
    // A negative extent would wrap through the unsigned multiply into an
    // allocation nobody can satisfy, so a hostile plane has no extent at all.
    const int width = texels.width > 0 ? texels.width : 0;
    const int height = texels.height > 0 ? texels.height : 0;

    distance_field field;
    field.width = width;
    field.height = height;

    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    field.texels.assign(count, 0);

    if (count == 0 || spread <= 0 || coverage.size() < count) {
        return field;
    }

    std::vector<float> to_covered(count);
    std::vector<float> to_uncovered(count);

    for (std::size_t index = 0; index < count; ++index) {
        const bool covered = coverage.subspan(index, 1).front() >= 128U;
        to_covered.at(index) = covered ? 0.0F : detail::far_away;
        to_uncovered.at(index) = covered ? detail::far_away : 0.0F;
    }

    detail::distance_transform::transform_plane(to_covered, width, height);
    detail::distance_transform::transform_plane(to_uncovered, width, height);

    const float unit = 127.0F / static_cast<float>(spread);

    for (std::size_t index = 0; index < count; ++index) {
        const std::uint8_t value = coverage.subspan(index, 1).front();

        float distance = value >= 128U ? std::sqrt(to_uncovered.at(index))
                                       : -std::sqrt(to_covered.at(index));

        if (value > 0U && value < 255U) {
            // Coverage tells where the outline crosses this texel far more
            // precisely than the binary distance transform can.
            distance = (static_cast<float>(value) / 255.0F) - 0.5F;
        }

        const float alpha =
            std::clamp(128.0F + (distance * unit), 0.0F, 255.0F);

        const auto texel = static_cast<std::uint8_t>(std::lround(alpha));

        field.texels.at(index) = texel;
    }

    return field;
}
} // namespace manotete::engine::ui
