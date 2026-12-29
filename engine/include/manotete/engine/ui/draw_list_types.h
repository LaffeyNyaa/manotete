#ifndef MANO_ENGINE_UI_DRAW_LIST_TYPES_H
#define MANO_ENGINE_UI_DRAW_LIST_TYPES_H

#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/rect.h"

/// One side of a pixel cross-fade: an image, the box it fills and the ratio of
/// the texture it is cropped from. A POD because a call names two of them, and
/// two bare adjacent rectangles would let a call hand the outgoing box to the
/// incoming side.
typedef struct mano_image_face {
    mano_texture_id_t texture;
    mano_rect_t area;
    float aspect;
} mano_image_face_t;

#endif // MANO_ENGINE_UI_DRAW_LIST_TYPES_H
