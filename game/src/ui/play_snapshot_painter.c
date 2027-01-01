#include "manotete/game/ui/play_snapshot_painter.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view_types.h"

#define MANO_PLAY_STAGE_SPRITE_SCALE 1.8F
#define MANO_PLAY_STAGE_SPRITE_TOP_GAP 0.08F
#define MANO_PLAY_STAGE_NON_HUMANOID_HEIGHT 0.55F
#define MANO_PLAY_STAGE_NON_HUMANOID_WIDTH 0.85F

// Where one sprite box is centred horizontally and the width/height ratio it
// is sized by.
typedef struct mano_play_sprite_fit {
    float center_x;
    float aspect;
} mano_play_sprite_fit_t;

static mano_rect_t play_sprite_box(mano_rect_t viewport,
                                   mano_play_sprite_fit_t fit, bool humanoid) {
    const float height =
        humanoid ? viewport.h * MANO_PLAY_STAGE_SPRITE_SCALE
                 : fminf(viewport.h * MANO_PLAY_STAGE_NON_HUMANOID_HEIGHT,
                         viewport.w * MANO_PLAY_STAGE_NON_HUMANOID_WIDTH /
                             fmaxf(0.01F, fit.aspect));

    const float width = height * fit.aspect;

    const float top =
        humanoid ? viewport.y + viewport.h * MANO_PLAY_STAGE_SPRITE_TOP_GAP
                 : viewport.y + (viewport.h - height) * 0.5F;

    const float center = viewport.x + viewport.w * fit.center_x;

    return (mano_rect_t){
        .x = center - width * 0.5F,
        .y = top,
        .w = width,
        .h = height,
    };
}

static void play_draw_sprite(mano_frame_t *frame, mano_play_stage_image_t image,
                             float center_x, float opacity, bool humanoid) {
    if (image.texture == MANO_TEXTURE_NONE || image.width <= 0.0F ||
        image.height <= 0.0F || opacity <= 0.0F) {
        return;
    }

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const mano_rect_t box =
        play_sprite_box(viewport,
                        (mano_play_sprite_fit_t){
                            .center_x = center_x,
                            .aspect = image.width / image.height,
                        },
                        humanoid);

    const mano_image_style_t style = {
        .tint =
            mano_color_scaled_alpha(mano_color_rgb(0xFFFFFFU, 255U), opacity),
        .radius = mano_uniform_corners(0.0F),
        .cover = false,
    };

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         image.texture, box, style, image.width / image.height);
}

void mano_play_snapshot_painter_draw(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_play_stage_snapshot_t *snapshot,
                                     float opacity) {
    if (snapshot == NULL) {
        return;
    }

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
        mano_play_stage_fill);

    if (snapshot->background != NULL && snapshot->background[0] != '\0') {
        mano_play_stage_image_t background = {0};

        if (mano_play_resolve_stage_image(game, snapshot->background,
                                          strlen(snapshot->background),
                                          &background)) {
            mano_play_draw_stage_background(frame, background);
        }
    }

    for (size_t index = 0; index < snapshot->sprites.count; ++index) {
        const mano_play_sprite_snapshot_t *sprite =
            &snapshot->sprites.items[index];

        if (sprite->path == NULL || sprite->path[0] == '\0') {
            continue;
        }

        mano_play_stage_image_t image = {0};

        if (mano_play_resolve_stage_image(game, sprite->path,
                                          strlen(sprite->path), &image)) {
            play_draw_sprite(frame, image, sprite->x, sprite->alpha * opacity,
                             sprite->humanoid);
        }
    }
}
