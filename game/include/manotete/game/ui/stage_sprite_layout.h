#ifndef MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
#define MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H

#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/stage_sprite_layout_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// One standing sprite's box for a viewport: the width follows the image's
/// width/height ratio, never its pixel dimensions, so two images with the same
/// ratio always show at the same size. A character marked humanoid keeps the
/// authored full-height, top-anchored display; one not marked humanoid is a
/// whole picture, fitted inside a smaller box and centred vertically, so it
/// never fills the screen.
engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  const sprite_fit &fit, bool humanoid);

/// Builds the pair of images one sprite change blends; a side whose image is
/// null or never reached VRAM stays empty, and a side without an image counts
/// as having no size.
stage_sprite_pair make_sprite_pair(const sprite_change &change);

struct stage_sprite_layout_helpers {
    /// Paints an expression change in one command that blends the two images
    /// pixel by pixel, so a pixel both pictures cover stays opaque and the
    /// stage behind never shows through a character mid-fade. A side that is
    /// missing falls back to the single-image fade the stage used before: an
    /// incoming sprite fades its whole box in, and an outgoing one waits out
    /// the fade when its replacement is still not in VRAM.
    static void stage_sprite_change(engine::ui::draw_list *draw,
                                    const engine::ui::rect &viewport,
                                    const stage_sprite_pair &sprites);

    /// Paints the stage background covering the viewport and keeping its ratio;
    /// does nothing while the image has not reached VRAM.
    static void draw_stage_background(engine::ui::draw_list *draw,
                                      const engine::ui::rect &viewport,
                                      const stage_image &background);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
