#ifndef MANOTETE_GAME_UI_CARD_SURFACE_H
#define MANOTETE_GAME_UI_CARD_SURFACE_H

#include <cstdint>
#include <optional>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/card_surface_types.h"

namespace manotete::game::ui {
/// Geometry of a standard card: the face sits one stroke inside the box so the
/// border ring stays free of the image and the bar.
card_geometry card_geometry_for(const engine::ui::rect &box,
                                float radius = engine::ui::theme::card_radius);

/// Geometry of a card painted straight onto the box, with no border ring to
/// inset for: a zoomed canvas card keeps the box, the face and the image on
/// the same rect at its scaled radius.
card_geometry card_geometry_flush(const engine::ui::rect &box, float radius);

/// The delete cross's box in the face's top-right corner; press routing and
/// painting must test the same rect, so both read it from here.
engine::ui::rect card_cross_slot(const card_geometry &card);

struct card_surface_helpers {
    static void draw_card_face(engine::ui::frame &frame,
                               const card_geometry &card,
                               const card_face_look &look);

    static void draw_card_feedback(engine::ui::frame &frame,
                                   const card_geometry &card,
                                   const card_feedback &feedback);

    static void draw_card_bar(engine::ui::frame &frame,
                              const card_geometry &card,
                              const card_bar_look &bar);

    /// Draws the delete cross with the shared danger ladder, faded with the
    /// card around it. `enabled` stops hover and press from building up on a
    /// card whose delete button is inert.
    static void draw_card_cross(engine::ui::frame &frame,
                                engine::ui::widget_id id,
                                engine::ui::widget_state &state,
                                const card_geometry &card, bool enabled,
                                float opacity = 1.0F);

    /// The large centred plus mark an add card carries in place of an image;
    /// the card's own face, feedback and label are drawn as for any other card.
    static void draw_card_plus_mark(engine::ui::frame &frame,
                                    const card_geometry &card,
                                    float opacity = 1.0F);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARD_SURFACE_H
