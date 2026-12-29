#ifndef MANO_GAME_UI_CARD_SURFACE_H
#define MANO_GAME_UI_CARD_SURFACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Height of the shared card name bar in dp.
#define MANO_CARD_BAR_HEIGHT 28.0F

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

/// Geometry of a standard card: the face sits one stroke inside the box so the
/// border ring stays free of the image and the bar.
mano_card_geometry_t mano_card_geometry_for(mano_rect_t box, float radius);

/// Geometry of a card painted straight onto the box, with no border ring to
/// inset for.
mano_card_geometry_t mano_card_geometry_flush(mano_rect_t box, float radius);

/// The delete cross's box in the face's top-right corner; press routing and
/// painting must test the same rect.
mano_rect_t mano_card_cross_slot(mano_card_geometry_t card);

/// Paints the flat face fill, the corner-clipped image and the optional border.
void mano_card_surface_draw_face(mano_frame_t *frame,
                                 const mano_card_geometry_t *card,
                                 const mano_card_face_look_t *look);

/// Paints the hover, press and selection overlays over a card image.
void mano_card_surface_draw_feedback(mano_frame_t *frame,
                                     const mano_card_geometry_t *card,
                                     const mano_card_feedback_t *feedback);

/// Paints the name bar, its rule and the centered, optionally clipped label.
void mano_card_surface_draw_bar(mano_frame_t *frame,
                                const mano_card_geometry_t *card,
                                const mano_card_bar_look_t *bar);

/// Draws the delete cross with the shared danger ladder, faded with the card.
/// `enabled` stops hover and press from building up on an inert cross.
void mano_card_surface_draw_cross(mano_frame_t *frame, mano_widget_id_t id,
                                  mano_widget_state_t *state,
                                  const mano_card_geometry_t *card,
                                  bool enabled, float opacity);

/// Draws the large centered plus mark an add card carries in place of an image.
void mano_card_surface_draw_plus_mark(mano_frame_t *frame,
                                      const mano_card_geometry_t *card,
                                      float opacity);

#endif // MANO_GAME_UI_CARD_SURFACE_H
