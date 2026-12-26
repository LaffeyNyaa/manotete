#ifndef MANOTETE_ENGINE_UI_DRAW_LIST_TYPES_H
#define MANOTETE_ENGINE_UI_DRAW_LIST_TYPES_H

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// One side of a pixel cross-fade: an image, the box it fills and the ratio of
/// the texture it is cropped from. A POD because a call names two of them, and
/// two bare adjacent rectangles would let a call hand the outgoing box to the
/// incoming side.
struct image_face {
    gpu::texture_id texture = gpu::texture_none;
    rect area;
    float aspect = 0.0F;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_DRAW_LIST_TYPES_H
