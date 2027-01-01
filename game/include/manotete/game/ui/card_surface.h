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
#include "manotete/game/ui/card_surface_types.h"

/// Height of the shared card name bar in dp.
#define MANO_CARD_BAR_HEIGHT 28.0F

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
void mano_card_surface_draw_face(const mano_frame_t *frame,
                                 const mano_card_geometry_t *card,
                                 const mano_card_face_look_t *look);

/// Paints the hover, press and selection overlays over a card image.
void mano_card_surface_draw_feedback(const mano_frame_t *frame,
                                     const mano_card_geometry_t *card,
                                     const mano_card_feedback_t *feedback);

/// Paints the name bar, its rule and the centered, optionally clipped label.
void mano_card_surface_draw_bar(const mano_frame_t *frame,
                                const mano_card_geometry_t *card,
                                const mano_card_bar_look_t *bar);

/// Draws the delete cross with the shared danger ladder, faded with the card.
/// `enabled` stops hover and press from building up on an inert cross.
void mano_card_surface_draw_cross(const mano_frame_t *frame,
                                  mano_widget_id_t id,
                                  const mano_widget_state_t *state,
                                  const mano_card_geometry_t *card,
                                  bool enabled, float opacity);

/// Draws the large centered plus mark an add card carries in place of an image.
void mano_card_surface_draw_plus_mark(const mano_frame_t *frame,
                                      const mano_card_geometry_t *card,
                                      float opacity);

#endif // MANO_GAME_UI_CARD_SURFACE_H
