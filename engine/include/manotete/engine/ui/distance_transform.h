#ifndef MANOTETE_ENGINE_UI_DISTANCE_TRANSFORM_H
#define MANOTETE_ENGINE_UI_DISTANCE_TRANSFORM_H

#include <cstddef>
#include <vector>

namespace manotete::engine::ui {
/// The stand-in for infinity a squared-distance plane starts from: finite so a
/// texel no covered pixel reaches still computes, and far beyond any extent the
/// field is built for.
inline constexpr float far_away = 1.0e9F;

/// The two-pass Euclidean distance transform of a squared-distance plane: each
/// pass solves the lower envelope of parabolas along one axis, so a plane costs
/// linear work per line rather than a search over every pair of texels.
struct distance_transform {
    /// Scratch space one plane transformation reuses for every line it visits,
    /// so a plane of many lines allocates its working buffers once instead of
    /// per line.
    struct edit_scratch {
        std::vector<float> line;
        std::vector<int> hull;
        std::vector<float> bounds;
    };

    /// One strided line of the plane: where it starts, how far its neighbours
    /// sit apart, and how many values it takes in; one value so the three
    /// offsets are never handed over in the wrong order.
    struct line_stride {
        std::size_t from = 0;
        std::size_t step = 0;
        std::size_t count = 0;
    };

    /// Transforms one strided line of the plane in place.
    /// @param values Plane the line belongs to.
    /// @param line Where the line starts, its stride and its length.
    /// @param state Scratch the caller reuses across the lines of one plane.
    /// @throws std::bad_alloc when the scratch space or the plane grows.
    static void transform_line(std::vector<float> &values,
                               const line_stride &line, edit_scratch &state);

    /// Transforms a whole `width` by `height` plane in place, one line down
    /// each axis, so the result is the exact Euclidean distance to the nearest
    /// zero.
    /// @param values Squared distances of the plane, row-major.
    /// @param width Texels per row.
    /// @param height Rows in the plane.
    /// @throws std::bad_alloc when the scratch space or the plane grows.
    static void transform_plane(std::vector<float> &values, int width,
                                int height);
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_DISTANCE_TRANSFORM_H
