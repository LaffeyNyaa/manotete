#include "mano/game/ui/menu_background_stage.h"

#include <algorithm>
#include <cstdint>
#include <utility>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/types.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/play/rules.h"
#include "mano/game/play/stage_motion.h"
#include "mano/game/ui/play_shared.h"

namespace mano::game::ui {

namespace {

using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::color;
using engine::ui::image_style;
using engine::ui::rect;

using play::stage_motion::sprite_minimum_opacity;
using play::stage_motion::sprite_scale;
using play::stage_motion::sprite_top_gap;

constexpr color sprite_tint{255, 255, 255, 255};

/** Resolves the image into `image`, asking the GPU for its size only when the
    texture changed; reports whether the image can be drawn. */
bool resolve_image(core::state &game, const std::string &path,
                   stage_image &image) {
    if (path.empty() || game.assets == nullptr || game.gpu == nullptr) {
        image = {};
        return false;
    }

    const texture_id texture = game.assets->texture(path);

    if (texture == texture_none) {
        image = {};
        return false;
    }

    if (image.texture == texture) {
        return image.width > 0.0f && image.height > 0.0f;
    }

    const std::pair<int, int> size = game.gpu->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {texture, static_cast<float>(size.first),
             static_cast<float>(size.second)};

    return true;
}

void draw_background(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, int scene,
                     menu_stage_images &images) {
    const char *path = room.scene_image(scene);

    if (path[0] == '\0') {
        images.background = {};
        images.background_path.clear();
        frame.draw->fill(frame.viewport, play_stage_fill);

        return;
    }

    if (images.background_path != path) {
        images.background_path.assign(path);
    }

    if (!resolve_image(game, images.background_path, images.background)) {
        frame.draw->fill(frame.viewport, play_stage_fill);

        return;
    }

    image_style style;
    style.cover = true;

    frame.draw->image(images.background.texture, frame.viewport, style,
                      images.background.width / images.background.height);
}

void draw_sprites(core::state &game, engine::ui::frame_state &frame,
                  const play::room &room, int scene,
                  menu_stage_images &images) {
    for (const play::player &member : room.players) {
        if (member.info.in_game == 0 || member.info.scene != scene ||
            member.alpha <= sprite_minimum_opacity) {
            continue;
        }

        const std::string &path =
            play::expression_path(member, play::current_expression(member));

        stage_image &sprite = images.sprites[member.info.id];

        if (!resolve_image(game, path, sprite)) {
            continue;
        }

        const float height = frame.viewport.h * sprite_scale;
        const float width = height * sprite.width / sprite.height;

        const rect box{frame.viewport.w * member.x - width * 0.5f,
                       frame.viewport.h * sprite_top_gap, width, height};

        image_style style;
        style.tint = sprite_tint.scaled_alpha(member.alpha);
        style.cover = false;

        frame.draw->image(sprite.texture, box, style, 0.0f);
    }
}

} // namespace

void draw_menu_stage(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, int scene,
                     menu_stage_images &images) {
    draw_background(game, frame, room, scene, images);
    draw_sprites(game, frame, room, scene, images);
}

void draw_menu_stage_mask(engine::ui::frame_state &frame, float alpha) {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);

    if (clamped <= 0.0f) {
        return;
    }

    frame.draw->fill(
        frame.viewport,
        color{0, 0, 0, static_cast<std::uint8_t>(clamped * 255.0f)});
}

} // namespace mano::game::ui
