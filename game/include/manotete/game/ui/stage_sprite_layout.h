#ifndef MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
#define MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H

#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/// Where one sprite box is centred horizontally and the width/height ratio it
/// is sized by; bundled because both are floats and swapping one for the other
/// silently warps the sprite.
struct sprite_fit {
    float center_x = 0.0F;
    float aspect = 1.0F;
};

/// Where one sprite is painted and how faded; bundled because a column and a
/// fade are both floats and swapping them just dims a wrong sprite.
struct sprite_paint {
    float center_x = 0.0F;
    float opacity = 1.0F;
};

/// One standing sprite's box for a viewport: the width follows the image's
/// width/height ratio, never its pixel dimensions, so two images with the same
/// ratio always show at the same size. A character marked humanoid keeps the
/// authored full-height, top-anchored display; one not marked humanoid is a
/// whole picture, fitted inside a smaller box and centred vertically, so it
/// never fills the screen.
engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  const sprite_fit &fit, bool humanoid);

/// The two images one sprite swap animates between, in the form a stage blends:
/// a side whose image never reached VRAM stays `engine::gpu::texture_none`, and
/// each side carries its own size and humanoid rule, because an expression can
/// move the box.
struct stage_sprite_pair {
    engine::gpu::texture_id previous = engine::gpu::texture_none;
    engine::gpu::texture_id current = engine::gpu::texture_none;
    float previous_width = 0.0F;
    float previous_height = 0.0F;
    float current_width = 0.0F;
    float current_height = 0.0F;
    sprite_paint paint;
    bool previous_humanoid = true;
    bool current_humanoid = true;

    /// How far the change has come, as the share of the incoming image.
    float fade = 1.0F;
};

/// Paints an expression change in one command that blends the two images pixel
/// by pixel, so a pixel both pictures cover stays opaque and the stage behind
/// never shows through a character mid-fade. A side that is missing falls back
/// to the single-image fade the stage used before: an incoming sprite fades its
/// whole box in, and an outgoing one waits out the fade when its replacement is
/// still not in VRAM.
void stage_sprite_change(engine::ui::draw_list *draw,
                         const engine::ui::rect &viewport,
                         const stage_sprite_pair &sprites);

/// A sprite change to build into a blend pair; bundled because the two image
/// sides and the two humanoid flags would otherwise be interchangeable.
struct sprite_change {
    const stage_image *previous = nullptr;
    const stage_image *current = nullptr;
    sprite_paint paint;
    bool previous_humanoid = true;
    bool current_humanoid = true;
    float fade = 1.0F;
};

/// Resolves the image at `path` into `image`, asking the GPU for its size only
/// when the texture changed; reports whether the image can be drawn. `path` is
/// already a cache key.
bool resolve_stage_image(core::state &game, std::string_view path,
                         stage_image &image);

/// The same resolution for a stored asset path, which joins the user directory
/// before it reaches the cache.
bool resolve_editor_stage_image(core::state &game, std::string_view path,
                                stage_image &image);

/// Paints the stage background covering the viewport and keeping its ratio;
/// does nothing while the image has not reached VRAM.
void draw_stage_background(engine::ui::draw_list *draw,
                           const engine::ui::rect &viewport,
                           const stage_image &background);

/// Builds the pair of images one sprite change blends; a side whose image is
/// null or never reached VRAM stays empty, and a side without an image counts
/// as having no size.
stage_sprite_pair make_sprite_pair(const sprite_change &change);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
