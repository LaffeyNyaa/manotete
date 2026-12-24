#include "manotete/engine/ui/types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/core/hash.h"

namespace manotete::engine::ui {
text_style make_text_style(int size, const color &tint, text_align align,
                           float line_height, font_face face) noexcept {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;
    style.face = face;

    return style;
}

corners uniform_corners(float value) noexcept {
    return {
        .top_left = value,
        .top_right = value,
        .bottom_right = value,
        .bottom_left = value,
    };
}

widget_id widget_key(std::string_view name) { return core::fnv1a(name); }

widget_id widget_key(std::string_view name, std::size_t index) {
    const std::string suffix = "#" + std::to_string(index);
    const std::uint64_t seed = core::fnv1a(std::string_view{suffix});
    return core::fnv1a(name, seed);
}

widget_id widget_key(widget_suffix key) {
    return core::fnv1a(key.prefix, core::fnv1a(key.suffix));
}
} // namespace manotete::engine::ui
