#ifndef MANO_GAME_UI_SCREEN_TYPES_H
#define MANO_GAME_UI_SCREEN_TYPES_H

#include <stdbool.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

/// The fixed areas of a page panel: the panel fill, the stroke inset a
/// scrolling region inside it draws in, and the padding inset the content
/// lays out in.
typedef struct mano_page_boxes {
    mano_rect_t panel;
    mano_rect_t scroll;
    mano_rect_t content;
} mano_page_boxes_t;

/// The gap below the header and the content padding of a page body. Bundled
/// so the two distances cannot trade places at a call site.
typedef struct mano_page_insets {
    float gap;
    float padding;
} mano_page_insets_t;

/// The font size, box height and text padding of a button.
typedef struct mano_button_metrics {
    int size;
    float padding;
    float height;
} mano_button_metrics_t;

/// An uploaded asset texture together with the size of its image.
typedef struct mano_image {
    mano_texture_id_t texture;
    int width;
    int height;
} mano_image_t;

/// @return Width over height of `image`, or 1 when it has not decoded yet.
float mano_image_aspect(const mano_image_t *image);

#endif // MANO_GAME_UI_SCREEN_TYPES_H
