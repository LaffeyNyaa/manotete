#include "manotete/game/ui/stage_sprite_layout.h"

#include <stddef.h>

#include "manotete/engine/ui/color.h"
#include "manotete/game/play/stage_motion.h"

static bool stage_image_ready(const mano_play_stage_image_t *image) {
    return image->texture != MANO_TEXTURE_NONE && image->width > 0.0F &&
           image->height > 0.0F;
}

static float face_aspect(float width, float height) {
    return height <= 0.0F ? 1.0F : width / height;
}

static mano_image_face_t sprite_face(mano_rect_t viewport,
                                     mano_sprite_fit_t fit, bool humanoid,
                                     mano_texture_id_t texture) {
    mano_image_face_t face;
    face.texture = texture;
    face.area = mano_stage_sprite_box(viewport, fit, humanoid);
    face.aspect = 0.0F;
    return face;
}

mano_rect_t mano_stage_sprite_box(mano_rect_t viewport, mano_sprite_fit_t fit,
                                  bool humanoid) {
    float aspect = fit.aspect;

    if (aspect <= 0.0F) {
        aspect = 1.0F;
    }

    float height = viewport.h * MANO_PLAY_STAGE_SPRITE_SCALE;
    float top = viewport.y + (viewport.h * MANO_PLAY_STAGE_SPRITE_TOP_GAP);

    if (!humanoid) {
        height = viewport.h * MANO_PLAY_STAGE_NON_HUMANOID_HEIGHT;
    }

    float width = height * aspect;

    if (!humanoid && width > viewport.w * MANO_PLAY_STAGE_NON_HUMANOID_WIDTH) {
        width = viewport.w * MANO_PLAY_STAGE_NON_HUMANOID_WIDTH;
        height = width / aspect;
    }

    if (!humanoid) {
        top = viewport.y + ((viewport.h - height) * 0.5F);
    }

    mano_rect_t box;
    box.x = viewport.x + (viewport.w * fit.center_x) - (width * 0.5F);
    box.y = top;
    box.w = width;
    box.h = height;
    return box;
}

void mano_stage_sprite_change(const mano_draw_list_t *draw,
                              mano_rect_t viewport,
                              const mano_stage_sprite_pair_t *sprites) {
    if (draw == NULL) {
        return;
    }

    const bool has_previous = sprites->previous != MANO_TEXTURE_NONE;
    const bool has_current = sprites->current != MANO_TEXTURE_NONE;

    // Only the one-sided fades scale the sprite's alpha: a blend leaves the
    // weight to the shader, so both images keep their own opacity where they
    // differ.
    const float opacity = has_previous && !has_current
                              ? sprites->paint.opacity * (1.0F - sprites->fade)
                              : sprites->paint.opacity;

    if (opacity <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
        return;
    }

    const mano_image_style_t style = {
        mano_color_scaled_alpha((mano_color_t){255, 255, 255, 255}, opacity),
        {0.0F, 0.0F, 0.0F, 0.0F},
        false,
    };

    const mano_sprite_fit_t earlier = {
        sprites->paint.center_x,
        face_aspect(sprites->previous_width, sprites->previous_height),
    };

    const mano_sprite_fit_t later = {
        sprites->paint.center_x,
        face_aspect(sprites->current_width, sprites->current_height),
    };

    mano_draw_list_crossfade(
        draw,
        sprite_face(viewport, earlier, sprites->previous_humanoid,
                    sprites->previous),
        sprite_face(viewport, later, sprites->current_humanoid,
                    sprites->current),
        style, sprites->fade);
}

void mano_stage_draw_background(const mano_draw_list_t *draw,
                                mano_rect_t viewport,
                                const mano_play_stage_image_t *background) {
    if (draw == NULL || !stage_image_ready(background)) {
        return;
    }

    const mano_image_style_t style = {
        {255, 255, 255, 255},
        {0.0F, 0.0F, 0.0F, 0.0F},
        true,
    };

    mano_draw_list_image(draw, background->texture, viewport, style,
                         background->width / background->height);
}

mano_stage_sprite_pair_t
mano_stage_make_sprite_pair(const mano_sprite_change_t *change) {
    const bool previous_ready =
        change->previous != NULL && stage_image_ready(change->previous);

    const bool current_ready =
        change->current != NULL && stage_image_ready(change->current);

    mano_stage_sprite_pair_t pair;

    pair.previous =
        previous_ready ? change->previous->texture : MANO_TEXTURE_NONE;

    pair.current = current_ready ? change->current->texture : MANO_TEXTURE_NONE;

    pair.previous_width =
        change->previous != NULL ? change->previous->width : 0.0F;

    pair.previous_height =
        change->previous != NULL ? change->previous->height : 0.0F;

    pair.current_width =
        change->current != NULL ? change->current->width : 0.0F;

    pair.current_height =
        change->current != NULL ? change->current->height : 0.0F;

    pair.paint = change->paint;
    pair.previous_humanoid = change->previous_humanoid;
    pair.current_humanoid = change->current_humanoid;
    pair.fade = change->fade;
    return pair;
}
