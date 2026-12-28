#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
namespace {
using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::rect;

constexpr float showcase_margin = 24.0F;

constexpr float showcase_side_share = 0.34F;

constexpr float showcase_slide = 44.0F;

constexpr float showcase_bottom_gap = 16.0F;

constexpr float showcase_fade_in_end = 0.075F;

constexpr float showcase_hold_end = 0.875F;

constexpr engine::ui::color showcase_tint{
    .r = 255,
    .g = 255,
    .b = 255,
    .a = 255,
};

float ease_share(float share) {
    const float clamped = std::clamp(share, 0.0F, 1.0F);
    return (clamped * clamped) * (3.0F - (2.0F * clamped));
}

float showcase_alpha(float progress) {
    if (progress <= 0.0F || progress >= 1.0F) {
        return 0.0F;
    }

    if (progress < showcase_fade_in_end) {
        return ease_share(progress / showcase_fade_in_end);
    }

    if (progress <= showcase_hold_end) {
        return 1.0F;
    }

    return 1.0F - ease_share((progress - showcase_hold_end) /
                             (1.0F - showcase_hold_end));
}

float showcase_slide_offset(float progress) {
    if (progress >= showcase_fade_in_end) {
        return 0.0F;
    }

    return (1.0F - ease_share(progress / showcase_fade_in_end)) *
           showcase_slide;
}

class showcase_image_loader {
  public:
    static texture_id showcase_texture(core::game &game, const play::room &room,
                                       float &aspect);
};

texture_id showcase_image_loader::showcase_texture(core::game &game,
                                                   const play::room &room,
                                                   float &aspect) {
    aspect = 0.0F;

    if (!room.item_display.has_image) {
        return texture_none;
    }

    play::driver *active = game.active_play_driver();

    if (active == nullptr) {
        return texture_none;
    }

    const std::string path =
        active->item_image_path(room.item_display.image_hash);

    if (path.empty()) {
        return texture_none;
    }

    const texture_id texture = game.assets()->texture(path);

    if (texture == texture_none) {
        return texture_none;
    }

    const std::pair<int, int> size = game.gpu()->texture_size(texture);

    if (size.second <= 0 || size.first <= 0) {
        return texture_none;
    }

    aspect = static_cast<float>(size.first) / static_cast<float>(size.second);

    return texture;
}

rect showcase_box(const frame &ui_frame, float actions_top) {
    const rect viewport = ui_frame.metrics().viewport();

    const float dialogue_top = play_dialogue_box(ui_frame).y;

    const float limit =
        actions_top > 0.0F ? std::min(dialogue_top, actions_top) : dialogue_top;

    const float bottom = limit - showcase_bottom_gap;

    const float side = std::max(
        1.0F, std::min(viewport.h * showcase_side_share, bottom - viewport.y));

    const float centred = viewport.x + (viewport.w * 0.25F) - (side * 0.5F);

    const float rightmost = viewport.x + viewport.w - showcase_margin - side;

    return {
        .x = std::clamp(centred, viewport.x + showcase_margin,
                        std::max(viewport.x + showcase_margin, rightmost)),
        .y = bottom - side,
        .w = side,
        .h = side,
    };
}
} // namespace

void play_view::draw_items_showcase(core::game &game, frame &frame) {
    play::room *room = game.active_play_room();

    if (room == nullptr || !room->item_display.active) {
        return;
    }

    const float progress = play::room::item_show_progress(
        *room, static_cast<std::uint64_t>(SDL_GetTicks()));

    if (progress >= 1.0F) {
        return;
    }

    const float opacity = showcase_alpha(progress);

    if (opacity <= 0.0F) {
        return;
    }

    float aspect = 0.0F;

    const texture_id texture =
        showcase_image_loader::showcase_texture(game, *room, aspect);

    if (texture == texture_none || aspect <= 0.0F) {
        return;
    }

    rect box = showcase_box(frame, hud().actions_top);

    box.y += showcase_slide_offset(progress);

    engine::ui::image_style style;
    style.cover = false;
    style.tint = showcase_tint.scaled_alpha(opacity);

    frame.surfaces().draw().image(
        texture, engine::ui::contain_rect(box, aspect), style, aspect);
}
} // namespace manotete::game::ui
