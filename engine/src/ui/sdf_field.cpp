#include "manotete/engine/ui/sdf_field.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace manotete::engine::ui {
namespace {
constexpr float far_away = 1.0e9F;

struct edit_scratch {
    std::vector<float> line;
    std::vector<int> hull;
    std::vector<float> bounds;
};

/// One strided line of the plane: where it starts, how far its neighbours sit
/// apart, and how many values it takes in; one value so the three offsets are
/// never handed over in the wrong order.
struct line_stride {
    std::size_t from = 0;
    std::size_t step = 0;
    std::size_t count = 0;
};

/// Transforms one line of squared distances in place with the two-pass
/// Euclidean distance transform.
struct sdf_helpers {
    static void transform_line(std::vector<float> &values,
                               const line_stride &line, edit_scratch &state) {
        const std::size_t count = line.count;

        if (count == 0) {
            return;
        }

        state.line.resize(count);
        state.hull.resize(count);
        state.bounds.resize(count + 1);

        for (std::size_t index = 0; index < count; ++index) {
            state.line.at(index) = values.at(line.from + (index * line.step));
        }

        int last = 0;
        state.hull.at(0) = 0;
        state.bounds.at(0) = -far_away;
        state.bounds.at(1) = far_away;

        for (std::size_t cursor = 1; cursor < count; ++cursor) {
            const auto position = static_cast<float>(cursor);

            const float candidate =
                state.line.at(cursor) + (position * position);

            float boundary = 0.0F;

            while (true) {
                const auto anchor = static_cast<float>(state.hull.at(last));

                boundary = (candidate - (state.line.at(state.hull.at(last)) +
                                         (anchor * anchor))) /
                           ((2.0F * position) - (2.0F * anchor));

                if (boundary > state.bounds.at(last) || last == 0) {
                    break;
                }

                --last;
            }

            ++last;
            state.hull.at(last) = static_cast<int>(cursor);
            state.bounds.at(last) = boundary;
            state.bounds.at(last + 1) = far_away;
        }

        last = 0;

        for (std::size_t cursor = 0; cursor < count; ++cursor) {
            const auto position = static_cast<float>(cursor);

            while (state.bounds.at(last + 1) < position) {
                ++last;
            }

            const float delta =
                position - static_cast<float>(state.hull.at(last));

            values.at(line.from + (cursor * line.step)) =
                (delta * delta) + state.line.at(state.hull.at(last));
        }
    }

    static void transform_plane(std::vector<float> &values, int width,
                                int height) {
        edit_scratch state;

        for (int row = 0; row < height; ++row) {
            sdf_helpers::transform_line(
                values,
                {
                    .from = static_cast<std::size_t>(row) *
                            static_cast<std::size_t>(width),
                    .step = 1U,
                    .count = static_cast<std::size_t>(width),
                },
                state);
        }

        for (int column = 0; column < width; ++column) {
            sdf_helpers::transform_line(
                values,
                {
                    .from = static_cast<std::size_t>(column),
                    .step = static_cast<std::size_t>(width),
                    .count = static_cast<std::size_t>(height),
                },
                state);
        }
    }
};
} // namespace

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
        to_covered.at(index) = covered ? 0.0F : far_away;
        to_uncovered.at(index) = covered ? far_away : 0.0F;
    }

    sdf_helpers::transform_plane(to_covered, width, height);
    sdf_helpers::transform_plane(to_uncovered, width, height);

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
