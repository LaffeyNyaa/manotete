#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_view.h"

#define MANO_PLAY_SHOWCASE_MARGIN 24.0F
#define MANO_PLAY_SHOWCASE_SIDE_SHARE 0.34F
#define MANO_PLAY_SHOWCASE_SLIDE 44.0F
#define MANO_PLAY_SHOWCASE_BOTTOM_GAP 16.0F
#define MANO_PLAY_SHOWCASE_FADE_IN_END 0.075F
#define MANO_PLAY_SHOWCASE_HOLD_END 0.875F

static const mano_color_t mano_play_showcase_tint = {
    255U,
    255U,
    255U,
    255U,
};

static float play_ease_share(float share) {
    const float clamped = fminf(1.0F, fmaxf(0.0F, share));
    return (clamped * clamped) * (3.0F - (2.0F * clamped));
}

static float play_showcase_alpha(float progress) {
    if (progress <= 0.0F || progress >= 1.0F) {
        return 0.0F;
    }

    if (progress < MANO_PLAY_SHOWCASE_FADE_IN_END) {
        return play_ease_share(progress / MANO_PLAY_SHOWCASE_FADE_IN_END);
    }

    if (progress <= MANO_PLAY_SHOWCASE_HOLD_END) {
        return 1.0F;
    }

    return 1.0F - play_ease_share((progress - MANO_PLAY_SHOWCASE_HOLD_END) /
                                  (1.0F - MANO_PLAY_SHOWCASE_HOLD_END));
}

static float play_showcase_slide_offset(float progress) {
    if (progress >= MANO_PLAY_SHOWCASE_FADE_IN_END) {
        return 0.0F;
    }

    return (1.0F - play_ease_share(progress / MANO_PLAY_SHOWCASE_FADE_IN_END)) *
           MANO_PLAY_SHOWCASE_SLIDE;
}

static mano_texture_id_t play_showcase_texture(mano_game_t *game,
                                               const mano_play_room_t *room,
                                               float *aspect) {
    *aspect = 0.0F;

    if (!room->item_display.has_image) {
        return MANO_TEXTURE_NONE;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    if (active == NULL) {
        return MANO_TEXTURE_NONE;
    }

    const mano_text_result_t path =
        mano_play_driver_item_image_path(active, room->item_display.image_hash);

    if (path.status != MANO_OK || path.text == NULL || path.text[0] == '\0') {
        free(path.text);
        return MANO_TEXTURE_NONE;
    }

    const mano_texture_id_t texture = mano_asset_cache_texture(
        mano_game_assets(game), path.text, strlen(path.text));

    free(path.text);

    if (texture == MANO_TEXTURE_NONE) {
        return MANO_TEXTURE_NONE;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu(game), texture);

    if (size.height <= 0 || size.width <= 0) {
        return MANO_TEXTURE_NONE;
    }

    *aspect = (float)size.width / (float)size.height;
    return texture;
}

static mano_rect_t play_showcase_box(mano_frame_t *frame, float actions_top) {
    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const float dialogue_top = mano_play_dialogue_box(frame).y;

    const float limit =
        actions_top > 0.0F ? fminf(dialogue_top, actions_top) : dialogue_top;

    const float bottom = limit - MANO_PLAY_SHOWCASE_BOTTOM_GAP;

    const float side =
        fmaxf(1.0F, fminf(viewport.h * MANO_PLAY_SHOWCASE_SIDE_SHARE,
                          bottom - viewport.y));

    const float centred = viewport.x + (viewport.w * 0.25F) - (side * 0.5F);

    const float rightmost =
        viewport.x + viewport.w - MANO_PLAY_SHOWCASE_MARGIN - side;

    return (mano_rect_t){
        .x = fminf(fmaxf(centred, viewport.x + MANO_PLAY_SHOWCASE_MARGIN),
                   fmaxf(viewport.x + MANO_PLAY_SHOWCASE_MARGIN, rightmost)),
        .y = bottom - side,
        .w = side,
        .h = side,
    };
}

void mano_play_view_draw_items_showcase(mano_play_view_t *view,
                                        const mano_game_t *game,
                                        const mano_frame_t *frame) {
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL || !room->item_display.active) {
        return;
    }

    const float progress =
        mano_play_room_item_show_progress(room, (uint64_t)SDL_GetTicks());

    if (progress >= 1.0F) {
        return;
    }

    const float opacity = play_showcase_alpha(progress);

    if (opacity <= 0.0F) {
        return;
    }

    float aspect = 0.0F;

    const mano_texture_id_t texture =
        play_showcase_texture(game, room, &aspect);

    if (texture == MANO_TEXTURE_NONE || aspect <= 0.0F) {
        return;
    }

    mano_rect_t box = play_showcase_box(
        frame, mano_play_view_state(view)->stage.hud.actions_top);

    box.y += play_showcase_slide_offset(progress);

    const mano_image_style_t style = {
        .tint = mano_color_scaled_alpha(mano_play_showcase_tint, opacity),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         texture, mano_contain_rect(box, aspect), style,
                         aspect);
}
