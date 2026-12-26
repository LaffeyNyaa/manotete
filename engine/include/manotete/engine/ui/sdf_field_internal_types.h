#ifndef MANOTETE_ENGINE_UI_SDF_FIELD_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_UI_SDF_FIELD_INTERNAL_TYPES_H

#include <cstddef>
#include <vector>

namespace manotete::engine::ui {
/// Scratch space one plane transformation reuses for every line it visits, so a
/// plane of many lines allocates its working buffers once instead of per line.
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
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SDF_FIELD_INTERNAL_TYPES_H
