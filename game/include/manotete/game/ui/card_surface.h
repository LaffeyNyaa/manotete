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

namespace manotete::game::ui {
enum class card_fit : std::uint8_t { Fill, Contain, Cover };

/// The height of the shared card name bar.
inline constexpr float card_bar_height = 28.0F;

/// The rects and the corner radius every part of one card paints with. A card
/// is drawn in a fixed order — face, image, overlays, name bar, cross — and
/// each part reads its geometry from here, so the image, the bar and the
/// overlays can never drift onto different rects the way three hand-copied
/// card implementations once did.
struct card_geometry {
    /// The outer rect: the fill and the optional border live here.
    engine::ui::rect box{};

    /// The inner rect the image, the overlays and the name bar share; a
    /// framed card keeps the 1dp border ring clear of them.
    engine::ui::rect face{};

    /// The corner radius of the outer rect; the face rounds one stroke
    /// tighter.
    float radius = engine::ui::theme::card_radius;
};

/// Geometry of a standard card: the face sits one stroke inside the box so the
/// border ring stays free of the image and the bar.
card_geometry card_geometry_for(const engine::ui::rect &box,
                                float radius = engine::ui::theme::card_radius);

/// Geometry of a card painted straight onto the box, with no border ring to
/// inset for: a zoomed canvas card keeps the box, the face and the image on
/// the same rect at its scaled radius.
card_geometry card_geometry_flush(const engine::ui::rect &box, float radius);

/// The flat face of a card: a filled box, its corner-clipped image, and an
/// optional 1dp border drawn last so it stays visible over the image.
struct card_face_look {
    engine::ui::color tint = engine::ui::theme::surface;

    /// A framed thumbnail draws this on the outer rect; an unframed card,
    /// which the theme gives no outline, leaves it unset.
    std::optional<engine::ui::color> border = std::nullopt;

    engine::gpu::texture_id image = engine::gpu::texture_none;
    float image_aspect = 1.0F;
    card_fit fit = card_fit::Fill;

    /// Dims the image on its own, for a card that stays readable while its
    /// picture recedes (the disabled grid card).
    float image_dim = 1.0F;

    float opacity = 1.0F;
};

/// The hover lift, the press shade and the selection brightening drawn over
/// the card image.
struct card_feedback {
    float hover = 0.0F;
    float press = 0.0F;

    /// The eased selection share: the caller glides it, and the lift paints in
    /// proportion, so selecting a card brightens instead of snapping.
    float selected = 0.0F;

    float opacity = 1.0F;
};

/// The name bar: the translucent band across the face's bottom edge, the 1dp
/// rule one stroke above it and the centered label.
struct card_bar_look {
    std::string_view name;
    engine::ui::color tint = engine::ui::theme::body_text;

    /// Bar height and label size; a zoomed canvas card scales both with the
    /// camera and clips the label to the bar instead of ellipsizing it.
    float height = card_bar_height;

    int font = engine::ui::theme::card_name_size;
    bool clip = false;
    bool ellipsis = false;

    float opacity = 1.0F;
};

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
