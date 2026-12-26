#include "manotete/engine/ui/distance_transform.h"

#include <cstddef>
#include <vector>

namespace manotete::engine::ui::detail {
void distance_transform::transform_line(std::vector<float> &values,
                                        const line_stride &line,
                                        edit_scratch &state) {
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

        const float candidate = state.line.at(cursor) + (position * position);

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

        const float delta = position - static_cast<float>(state.hull.at(last));

        values.at(line.from + (cursor * line.step)) =
            (delta * delta) + state.line.at(state.hull.at(last));
    }
}

void distance_transform::transform_plane(std::vector<float> &values, int width,
                                         int height) {
    edit_scratch state;

    for (int row = 0; row < height; ++row) {
        distance_transform::transform_line(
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
        distance_transform::transform_line(
            values,
            {
                .from = static_cast<std::size_t>(column),
                .step = static_cast<std::size_t>(width),
                .count = static_cast<std::size_t>(height),
            },
            state);
    }
}
} // namespace manotete::engine::ui::detail
