#ifndef MANOTETE_ENGINE_UI_TEXT_PREBAKER_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_UI_TEXT_PREBAKER_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// One glyph a prebake worker was asked to rasterize.
struct bake_request {
    font_face face = font_face::Body;
    std::uint32_t codepoint = 0;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_PREBAKER_INTERNAL_TYPES_H
