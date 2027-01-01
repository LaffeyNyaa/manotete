#include "manotete/game/ui/menu_background_subtitle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

#define MANO_SUBTITLE_FADE_IN_SECONDS 0.25F
#define MANO_SUBTITLE_FADE_OUT_SECONDS 0.3F
#define MANO_SUBTITLE_TEXT_HOLD_MS 6500.0
#define MANO_SUBTITLE_WIDTH_SHARE 0.72F
#define MANO_SUBTITLE_BOTTOM_MARGIN 56.0F
#define MANO_SUBTITLE_TEXT_SIZE 24
#define MANO_SUBTITLE_SHADOW_ALPHA_SHARE 0.65F

static void set_line(mano_menu_subtitle_t *subtitle, const char *name,
                     size_t name_size, const char *text, size_t text_size) {
    char *formatted = NULL;

    if (name_size > 0U) {
        char *name_copy = malloc(name_size + 1U);
        char *text_copy = malloc(text_size + 1U);

        if (name_copy != NULL && text_copy != NULL) {
            memcpy(name_copy, name, name_size);
            name_copy[name_size] = '\0';
            memcpy(text_copy, text, text_size);
            text_copy[text_size] = '\0';

            const mano_text_result_t result = mano_locale_format(
                mano_locale_instance(), "menuBackgroundSubtitle", name_copy,
                text_copy);

            if (result.status == MANO_OK && result.text != NULL) {
                formatted = result.text;
            }
        }

        free(name_copy);
        free(text_copy);
    }

    if (formatted != NULL) {
        free(subtitle->line);
        subtitle->line = formatted;
        return;
    }

    char *copy = malloc(text_size + 1U);

    if (copy == NULL) {
        return;
    }

    memcpy(copy, text, text_size);
    copy[text_size] = '\0';
    free(subtitle->line);
    subtitle->line = copy;
}

void mano_menu_subtitle_destroy(mano_menu_subtitle_t *subtitle) {
    free(subtitle->line);
    subtitle->line = NULL;
}

void mano_menu_subtitle_reset(mano_menu_subtitle_t *subtitle,
                              uint64_t playhead_ms) {
    subtitle->state = MANO_MENU_SUBTITLE_PHASE_HIDDEN;
    subtitle->alpha = 0.0F;
    subtitle->shown = false;
    subtitle->voiced = false;
    subtitle->voice_seen = false;
    subtitle->dialog_ms = 0U;
    subtitle->has_scene = false;
    subtitle->scene = 0;
    subtitle->floor_ms = playhead_ms;
}

void mano_menu_subtitle_advance(mano_menu_subtitle_t *subtitle,
                                const char *speaker_name, size_t speaker_size,
                                const char *text, size_t text_size,
                                bool dialog_active, bool dialog_voice,
                                uint64_t dialog_ms, bool voice_active,
                                double position, double delta) {
    const bool heard = dialog_ms >= subtitle->floor_ms || voice_active;
    const bool fresh = dialog_active && text_size > 0U && heard;

    if (fresh && (!subtitle->shown || dialog_ms > subtitle->dialog_ms)) {
        subtitle->shown = true;
        subtitle->voiced = dialog_voice;
        subtitle->dialog_ms = dialog_ms;
        subtitle->voice_seen = false;
        subtitle->alpha = 0.0F;
        subtitle->state = MANO_MENU_SUBTITLE_PHASE_FADE_IN;
        set_line(subtitle, speaker_name, speaker_size, text, text_size);
    }

    if (voice_active) {
        subtitle->voice_seen = true;
    }

    switch (subtitle->state) {
    case MANO_MENU_SUBTITLE_PHASE_HIDDEN:
        break;

    case MANO_MENU_SUBTITLE_PHASE_FADE_IN:
        subtitle->alpha = mano_anim_approach(
            subtitle->alpha,
            (mano_anim_glide_t){.target = 1.0F,
                                .speed = 1.0F / MANO_SUBTITLE_FADE_IN_SECONDS},
            (float)delta);

        if (subtitle->alpha >= 1.0F) {
            subtitle->alpha = 1.0F;
            subtitle->state = MANO_MENU_SUBTITLE_PHASE_HOLD;
        }

        break;

    case MANO_MENU_SUBTITLE_PHASE_HOLD: {
        const double elapsed_ms =
            (position * 1000.0) - (double)subtitle->dialog_ms;

        const bool reading =
            (subtitle->voiced ? !subtitle->voice_seen : true) &&
            elapsed_ms < MANO_SUBTITLE_TEXT_HOLD_MS;

        if (!voice_active && !reading) {
            subtitle->state = MANO_MENU_SUBTITLE_PHASE_FADE_OUT;
        }

        break;
    }

    case MANO_MENU_SUBTITLE_PHASE_FADE_OUT:
        subtitle->alpha = mano_anim_approach(
            subtitle->alpha,
            (mano_anim_glide_t){.target = 0.0F,
                                .speed = 1.0F / MANO_SUBTITLE_FADE_OUT_SECONDS},
            (float)delta);

        if (subtitle->alpha <= 0.0F) {
            subtitle->alpha = 0.0F;
            subtitle->state = MANO_MENU_SUBTITLE_PHASE_HIDDEN;
        }

        break;
    }
}

bool mano_menu_subtitle_scene(const mano_menu_subtitle_t *subtitle,
                              int *out_scene) {
    if (subtitle->state == MANO_MENU_SUBTITLE_PHASE_HIDDEN ||
        subtitle->state == MANO_MENU_SUBTITLE_PHASE_FADE_OUT ||
        !subtitle->has_scene) {
        return false;
    }

    *out_scene = subtitle->scene;
    return true;
}

void mano_menu_subtitle_draw(const mano_frame_t *frame,
                             const mano_menu_subtitle_t *subtitle) {
    if (subtitle->state == MANO_MENU_SUBTITLE_PHASE_HIDDEN ||
        subtitle->alpha <= 0.0F || subtitle->line == NULL ||
        subtitle->line[0] == '\0') {
        return;
    }

    const size_t size = strlen(subtitle->line);

    mano_text_style_t style = mano_make_text_style(
        MANO_SUBTITLE_TEXT_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, subtitle->alpha),
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    style.wrap = true;

    const float frame_width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame));

    const float frame_bottom =
        (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame));

    const float width = frame_width * MANO_SUBTITLE_WIDTH_SHARE;

    const float height = mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), subtitle->line,
        size, &style, width);

    const mano_rect_t box = {
        .x = (frame_width * 0.5F) - (width * 0.5F),
        .y = frame_bottom - MANO_SUBTITLE_BOTTOM_MARGIN - height,
        .w = width,
        .h = height,
    };

    const mano_rect_t shadow_box = {
        .x = box.x + 1.0F, .y = box.y + 1.0F, .w = box.w, .h = box.h};

    const mano_text_style_t shadow_style = mano_make_text_style(
        MANO_SUBTITLE_TEXT_SIZE,
        (mano_color_t){
            .r = 0U,
            .g = 0U,
            .b = 0U,
            .a = (uint8_t)(subtitle->alpha * MANO_SUBTITLE_SHADOW_ALPHA_SHARE *
                           255.0F)},
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          subtitle->line, size, shadow_box, &shadow_style);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          subtitle->line, size, box, &style);
}
