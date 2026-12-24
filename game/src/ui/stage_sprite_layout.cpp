#include "manotete/game/ui/stage_sprite_layout.h"

#include <cstdint>
#include <string_view>
#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
namespace {
struct stage_sprite_layout_local {
    static bool resolve_texture_image(core::game &game,
                                      engine::gpu::texture_id texture_id,
                                      stage_image &stage_image);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
constexpr engine::ui::color sprite_blend_tint{
    .r = 255,
    .g = 255,
    .b = 255,
    .a = 255,
};

bool stage_image_ready(const stage_image &image) {
    return image.texture != engine::gpu::texture_none && image.width > 0.0F &&
           image.height > 0.0F;
}

bool stage_sprite_layout_local::resolve_texture_image(
    core::game &game, engine::gpu::texture_id texture, stage_image &image) {
    if (texture == engine::gpu::texture_none) {
        image = {};
        return false;
    }

    if (image.texture == texture) {
        return stage_image_ready(image);
    }

    const std::pair<int, int> size = game.gpu()->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {
        .texture = texture,
        .width = static_cast<float>(size.first),
        .height = static_cast<float>(size.second),
    };

    return true;
}

/// The ratio a sprite box is sized by; a side with no size yet counts as
/// square, since nothing of it reaches the screen.
/// @param width Width in logical pixels.
/// @param height Height in logical pixels.
/// @return Computed value in the units of the surrounding layout.
float face_aspect(float width, float height) {
    return height <= 0.0F ? 1.0F : width / height;
}

/// A sprite's box is already sized by its own texture, so the blend crops
/// nothing inside it and passes no ratio to crop by.
/// @param viewport Read-only engine::ui::rect borrowed for the call.
/// @param fit Read-only sprite_fit borrowed for the call.
/// @param humanoid True to enable humanoid; false to leave it off.
/// @param texture Borrowed engine::gpu::texture_id supplied by the caller.
engine::ui::image_face sprite_face(const engine::ui::rect &viewport,
                                   const sprite_fit &fit, bool humanoid,
                                   engine::gpu::texture_id texture) {
    return {
        .texture = texture,
        .area = stage_sprite_box(viewport, fit, humanoid),
        .aspect = 0.0F,
    };
}
} // namespace

engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  const sprite_fit &fit, bool humanoid) {
    float aspect = fit.aspect;

    if (aspect <= 0.0F) {
        aspect = 1.0F;
    }

    float height = viewport.h * play::stage_motion::sprite_scale;
    float top = viewport.y + (viewport.h * play::stage_motion::sprite_top_gap);

    if (!humanoid) {
        height = viewport.h * play::stage_motion::sprite_non_humanoid_height;
    }

    float width = height * aspect;

    if (!humanoid &&
        width > viewport.w * play::stage_motion::sprite_non_humanoid_width) {
        width = viewport.w * play::stage_motion::sprite_non_humanoid_width;
        height = width / aspect;
    }

    if (!humanoid) {
        top = viewport.y + ((viewport.h - height) * 0.5F);
    }

    return {
        .x = viewport.x + (viewport.w * fit.center_x) - (width * 0.5F),
        .y = top,
        .w = width,
        .h = height,
    };
}

void stage_sprite_layout_helpers::stage_sprite_change(
    engine::ui::draw_list *draw, const engine::ui::rect &viewport,
    const stage_sprite_pair &sprites) {
    const bool has_previous = sprites.previous != engine::gpu::texture_none;
    const bool has_current = sprites.current != engine::gpu::texture_none;

    // Only the one-sided fades scale the sprite's alpha: a blend leaves the
    // weight to the shader, so the two images keep their own opacity where they
    // differ.
    const float opacity = has_previous && !has_current
                              ? sprites.paint.opacity * (1.0F - sprites.fade)
                              : sprites.paint.opacity;

    if (opacity <= play::stage_motion::sprite_minimum_opacity) {
        return;
    }

    engine::ui::image_style style;
    style.tint = sprite_blend_tint.scaled_alpha(opacity);
    style.cover = false;

    const sprite_fit earlier{
        .center_x = sprites.paint.center_x,
        .aspect = face_aspect(sprites.previous_width, sprites.previous_height),
    };

    const sprite_fit later{
        .center_x = sprites.paint.center_x,
        .aspect = face_aspect(sprites.current_width, sprites.current_height),
    };

    draw->crossfade(
        sprite_face(viewport, earlier, sprites.previous_humanoid,
                    sprites.previous),
        sprite_face(viewport, later, sprites.current_humanoid, sprites.current),
        style, sprites.fade);
}

bool ui::editor_host::resolve_stage_image(std::string_view path,
                                          stage_image &image) const {
    core::game &game = owner();

    if (path.empty() || game.assets() == nullptr || game.gpu() == nullptr) {
        image = {};
        return false;
    }

    return stage_sprite_layout_local::resolve_texture_image(
        game, game.assets()->texture(path), image);
}

bool ui::editor_host::resolve_editor_stage_image(std::string_view path,
                                                 stage_image &image) const {
    core::game &game = owner();

    if (path.empty() || game.assets() == nullptr || game.gpu() == nullptr) {
        image = {};
        return false;
    }

    return stage_sprite_layout_local::resolve_texture_image(
        game, game.resolve_texture(path), image);
}

void stage_sprite_layout_helpers::draw_stage_background(
    engine::ui::draw_list *draw, const engine::ui::rect &viewport,
    const stage_image &background) {
    if (!stage_image_ready(background)) {
        return;
    }

    engine::ui::image_style style;
    style.cover = true;

    draw->image(background.texture, viewport, style,
                background.width / background.height);
}

stage_sprite_pair make_sprite_pair(const sprite_change &change) {
    const bool previous_ready =
        change.previous != nullptr && stage_image_ready(*change.previous);

    const bool current_ready =
        change.current != nullptr && stage_image_ready(*change.current);

    return {
        .previous = previous_ready ? change.previous->texture
                                   : engine::gpu::texture_none,
        .current =
            current_ready ? change.current->texture : engine::gpu::texture_none,
        .previous_width =
            change.previous != nullptr ? change.previous->width : 0.0F,
        .previous_height =
            change.previous != nullptr ? change.previous->height : 0.0F,
        .current_width =
            change.current != nullptr ? change.current->width : 0.0F,
        .current_height =
            change.current != nullptr ? change.current->height : 0.0F,
        .paint = change.paint,
        .previous_humanoid = change.previous_humanoid,
        .current_humanoid = change.current_humanoid,
        .fade = change.fade,
    };
}
} // namespace manotete::game::ui
