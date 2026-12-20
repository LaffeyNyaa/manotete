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
using engine::ui::color;

using play::stage_motion::sprite_minimum_opacity;

void draw_background(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, std::optional<int> scene,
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

    if (!resolve_stage_image(game, images.background_path, images.background)) {
        frame.draw->fill(frame.viewport, play_stage_fill);
        return;
    }

    draw_stage_background(frame.draw, frame.viewport, images.background);
}

void draw_sprites(core::state &game, engine::ui::frame_state &frame,
                  const play::room &room, menu_stage_images &images) {
    for (const play::player &member : room.players) {
        if (member.info.in_game == 0 ||
            member.alpha <= sprite_minimum_opacity) {
            continue;
        }

        std::array<stage_image, 2> &slots = images.sprites[member.info.id];

        const std::uint32_t current = play::current_expression(member);

        const std::uint32_t earlier =
            member.previous_expression.value_or(current);

        resolve_stage_image(game, play::expression_path(member, current),
                            slots.at(0));

        const bool has_previous = member.previous_expression.has_value() &&
                                  member.expression_fade < 1.0F;

        if (has_previous) {
            resolve_stage_image(game, play::expression_path(member, earlier),
                                slots.at(1));
        }

        // The earlier expression is the same character's, so one command blends
        // the two pixel by pixel: wherever both pictures are opaque the sprite
        // stays opaque and only the features that changed move.
        stage_sprite_change(
            frame.draw, frame.viewport,
            make_sprite_pair({
                .previous = has_previous ? &slots.at(1) : nullptr,
                .current = &slots.at(0),
                .paint = {.center_x = member.x, .opacity = member.alpha},
                .previous_humanoid = play::expression_humanoid(member, earlier),
                .current_humanoid = play::expression_humanoid(member, current),
                .fade = member.expression_fade,
            }));
    }
}
} // namespace

void draw_menu_stage(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, std::optional<int> scene,
                     menu_stage_images &images) {
    draw_background(game, frame, room, scene, images);
    draw_sprites(game, frame, room, images);
}

void draw_menu_stage_mask(engine::ui::frame_state &frame, float alpha) {
    const float clamped = std::clamp(alpha, 0.0F, 1.0F);

    if (clamped <= 0.0F) {
        return;
    }

    frame.draw->fill(frame.viewport,
                     color{
                         .r = 0,
                         .g = 0,
                         .b = 0,
                         .a = static_cast<std::uint8_t>(clamped * 255.0F),
                     });
}
} // namespace manotete::game::ui
