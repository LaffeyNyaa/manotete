#ifndef MANO_GAME_UI_CARD_SURFACE_TYPES_H
#define MANO_GAME_UI_CARD_SURFACE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// How an image fills a card face.
typedef enum mano_card_fit {
    MANO_CARD_FIT_FILL = 0,
    MANO_CARD_FIT_CONTAIN,
    MANO_CARD_FIT_COVER
} mano_card_fit_t;

/// The boxes and corner radius every part of one card paints with.
typedef struct mano_card_geometry {
    mano_rect_t box;
    mano_rect_t face;
    float radius;
} mano_card_geometry_t;

/// The flat face of a card: a filled box, an optional corner-clipped image,
/// and an optional 1dp border drawn last so it stays visible over the image.
typedef struct mano_card_face_look {
    mano_color_t tint;
    bool has_border;
    mano_color_t border;
    mano_texture_id_t image;
    float image_aspect;
    mano_card_fit_t fit;
    float image_dim;
    float opacity;
} mano_card_face_look_t;

/// The hover lift, press shade and eased selection drawn over the card image.
typedef struct mano_card_feedback {
    float hover;
    float press;
    float selected;
    float opacity;
} mano_card_feedback_t;

/// The translucent bar across the face's bottom edge and its centered label.
typedef struct mano_card_bar_look {
    const char *name;
    size_t name_size;
    mano_color_t tint;
    float height;
    int font;
    bool clip;
    bool ellipsis;
    float opacity;
} mano_card_bar_look_t;

#endif // MANO_GAME_UI_CARD_SURFACE_TYPES_H
