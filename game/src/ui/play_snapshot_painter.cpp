#include "manotete/game/ui/play_snapshot_painter.h"

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view_types.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/stage_sprite_layout_types.h"

namespace manotete::game::ui {
namespace {
using engine::ui::image_style;
constexpr color sprite_tint{.r = 255, .g = 255, .b = 255, .a = 255};
} // namespace

void play_snapshot_painter::draw_sprite(frame &frame, const stage_image &image,
                                        const sprite_paint &paint,
                                        bool humanoid) {
    const rect box = stage_sprite_box(
        frame.metrics().viewport(),
        {.center_x = paint.center_x, .aspect = image.width / image.height},
        humanoid);

    image_style style;
    style.tint = sprite_tint.scaled_alpha(paint.opacity);
    style.cover = false;

    frame.surfaces().draw().image(image.texture, box, style, 0.0F);
}

void play_snapshot_painter::draw(core::game &game, frame &frame,
                                 const play_stage_snapshot &snapshot,
                                 float opacity) {
    frame.surfaces().draw().fill(frame.metrics().viewport(), play_stage_fill);

    stage_image background;

    if (game.editors_ui().resolve_stage_image(snapshot.background,
                                              background)) {
        stage_sprite_layout_helpers::draw_stage_background(
            &frame.surfaces().draw(), frame.metrics().viewport(), background);
    }

    for (const play_sprite_snapshot &sprite : snapshot.sprites) {
        stage_image image;

        if (game.editors_ui().resolve_stage_image(sprite.path, image)) {
            draw_sprite(
                frame, image,
                {.center_x = sprite.x, .opacity = sprite.alpha * opacity},
                sprite.humanoid);
        }
    }
}
} // namespace manotete::game::ui
