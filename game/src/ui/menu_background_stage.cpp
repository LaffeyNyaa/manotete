#include "manotete/game/ui/menu_background_stage.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/stage_sprite_layout.h"

namespace manotete::game::ui {
namespace {
using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::color;
using engine::ui::image_style;
using engine::ui::rect;

using play::stage_motion::sprite_minimum_opacity;

constexpr color sprite_tint{.r = 255, .g = 255, .b = 255, .a = 255};

/** Resolves the image into `image`, asking the GPU for its size only when the
    texture changed; reports whether the image can be drawn. */
bool resolve_image(core::state &game, std::string_view path,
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

    image = {
        .texture = texture,
        .width = static_cast<float>(size.first),
        .height = static_cast<float>(size.second),
    };

    return true;
}

void draw_background(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, int scene,
                     menu_stage_images &images) {
    const std::string_view path = room.scene_image(scene);

    if (path.empty()) {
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

void draw_sprite(engine::ui::frame_state &frame, const stage_image &image,
                 const sprite_paint &paint, bool humanoid) {
    const rect box = stage_sprite_box(
        frame.viewport,
        {.center_x = paint.center_x, .aspect = image.width / image.height},
        humanoid);

    image_style style;
    style.tint = sprite_tint.scaled_alpha(paint.opacity);
    style.cover = false;

    frame.draw->image(image.texture, box, style, 0.0f);
}

void draw_sprites(core::state &game, engine::ui::frame_state &frame,
                  const play::room &room, menu_stage_images &images) {
    for (const play::player &member : room.players) {
        if (member.info.in_game == 0 ||
            member.alpha <= sprite_minimum_opacity) {
            continue;
        }

        std::array<stage_image, 2> &slots = images.sprites[member.info.id];

        const bool current_ready = resolve_image(
            game,
            play::expression_path(member, play::current_expression(member)),
            slots.at(0));

        const bool has_previous = member.previous_expression.has_value() &&
                                  member.expression_fade < 1.0f;

        const float current_opacity =
            (has_previous ? member.alpha * member.expression_fade
                          : member.alpha);

        const bool show_current =
            current_ready && current_opacity > sprite_minimum_opacity;

        if (has_previous) {
            const std::uint32_t earlier = member.previous_expression.value();

            const bool previous_ready = resolve_image(
                game, play::expression_path(member, earlier), slots.at(1));

            // The previous frame is the same character's earlier expression, so
            // it is held fully opaque underneath while the new one fades in;
            // fading it out as well would show the scene through the character.
            const float previous_opacity = member.alpha;

            if (previous_ready && previous_opacity > sprite_minimum_opacity) {
                draw_sprite(frame, slots.at(1),
                            {.center_x = member.x, .opacity = previous_opacity},
                            member.character.humanoid);
            }
        }

        if (show_current) {
            draw_sprite(frame, slots.at(0),
                        {.center_x = member.x, .opacity = current_opacity},
                        member.character.humanoid);
        }
    }
}
} // namespace

void draw_menu_stage(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, int scene,
                     menu_stage_images &images) {
    draw_background(game, frame, room, scene, images);
    draw_sprites(game, frame, room, images);
}

void draw_menu_stage_mask(engine::ui::frame_state &frame, float alpha) {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);

    if (clamped <= 0.0f) {
        return;
    }

    frame.draw->fill(frame.viewport,
                     color{
                         .r = 0,
                         .g = 0,
                         .b = 0,
                         .a = static_cast<std::uint8_t>(clamped * 255.0f),
                     });
}
} // namespace manotete::game::ui
