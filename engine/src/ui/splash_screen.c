#include "manotete/engine/ui/splash_screen.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/i18n/locale_types.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

#include "locales_embedded.h"

// The one splash panel is a fixed card centred in the window, with a title
// strip and the shared progress bar underneath it.
static const float PANEL_WIDTH = 460.0F;
static const float PANEL_HEIGHT = 120.0F;
static const float PANEL_PADDING = 24.0F;
static const float TITLE_HEIGHT = 30.0F;
static const float TITLE_GAP = 18.0F;
static const float TRACK_HEIGHT = 24.0F;
static const float TRACK_RADIUS = 12.0F;
static const int TITLE_SIZE = 24;

// Fading in is quicker than fading out so the panel never lingers opaque.
static const float FADE_IN_SPEED = 6.0F;
static const float FADE_OUT_SPEED = 4.0F;

// The atlas is primed with every character the percentage label can print.
static const char PERCENT_ALPHABET[] = "0123456789%";

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

// The localized title of a startup stage, borrowed from the active locale; a
// missing entry degrades to an empty run rather than a NULL text.
static const char *phase_key(mano_splash_phase_t phase, size_t *key_size) {
    if (phase == MANO_SPLASH_PHASE_MIGRATE) {
        *key_size = strlen(mano_i18n_embedded_key_migrateFromOldVersion);
        return mano_i18n_embedded_key_migrateFromOldVersion;
    }

    if (phase == MANO_SPLASH_PHASE_SHADERS) {
        *key_size = strlen(mano_i18n_embedded_key_shaderCompiling);
        return mano_i18n_embedded_key_shaderCompiling;
    }

    *key_size = strlen(mano_i18n_embedded_key_fontBaking);

    return mano_i18n_embedded_key_fontBaking;
}

void mano_splash_advance_fade(float *alpha, float delta_time, bool shown) {
    if (alpha == NULL) {
        return;
    }

    const float target = shown ? 1.0F : 0.0F;
    const float speed = shown ? FADE_IN_SPEED : FADE_OUT_SPEED;
    const float step = delta_time * speed;

    if (shown) {
        const float next = *alpha + step;
        *alpha = next < target ? next : target;
    } else {
        const float next = *alpha - step;
        *alpha = next > target ? next : target;
    }
}

void mano_splash_draw(mano_draw_list_t *draw, mano_text_engine_t *text,
                      mano_rect_t viewport, float alpha,
                      mano_splash_phase_t phase, float progress) {
    if (draw == NULL || text == NULL) {
        return;
    }

    const float fraction = clamp_unit(progress);
    const float fade = clamp_unit(alpha);

    mano_draw_list_fill(draw, viewport, mano_theme_backdrop);

    const mano_rect_t panel = {
        .x = mano_rect_center_x(viewport) - (PANEL_WIDTH * 0.5F),
        .y = mano_rect_center_y(viewport) - (PANEL_HEIGHT * 0.5F),
        .w = PANEL_WIDTH,
        .h = PANEL_HEIGHT,
    };

    mano_draw_list_fill_rounded(
        draw, panel,
        mano_color_scaled_alpha(mano_color_with_alpha(mano_theme_dialog, 0xF5),
                                fade),
        mano_uniform_corners(MANO_THEME_PANEL_RADIUS));

    mano_draw_list_stroke(
        draw, panel, mano_color_scaled_alpha(mano_theme_border_strong, fade),
        mano_uniform_corners(MANO_THEME_PANEL_RADIUS), MANO_THEME_STROKE);

    mano_text_style_t title = mano_make_text_style(
        TITLE_SIZE, mano_color_scaled_alpha(mano_theme_body_text, fade),
        MANO_TEXT_ALIGN_CENTER, TITLE_HEIGHT, MANO_FONT_FACE_TITLE);

    size_t key_size = 0;
    const char *key = phase_key(phase, &key_size);

    const char *title_text =
        mano_locale_tr(mano_locale_instance(), key, key_size);

    if (title_text == NULL) {
        title_text = "";
    }

    mano_text_engine_draw(text, draw, title_text, strlen(title_text),
                          (mano_rect_t){
                              .x = panel.x + PANEL_PADDING,
                              .y = panel.y + PANEL_PADDING,
                              .w = panel.w - (PANEL_PADDING * 2.0F),
                              .h = TITLE_HEIGHT,
                          },
                          &title);

    const mano_rect_t track = {
        .x = panel.x + PANEL_PADDING,
        .y = panel.y + PANEL_PADDING + TITLE_HEIGHT + TITLE_GAP,
        .w = panel.w - (PANEL_PADDING * 2.0F),
        .h = TRACK_HEIGHT,
    };

    const mano_color_t faded =
        mano_color_scaled_alpha(mano_theme_selected, fade);

    mano_progress_bar_style_t bar = mano_progress_bar_style_default();

    bar.radius = mano_uniform_corners(TRACK_RADIUS);
    bar.track = faded;
    bar.border = mano_color_scaled_alpha(mano_theme_border, fade);
    bar.fill = mano_color_scaled_alpha(mano_theme_blue, fade);
    bar.text = mano_color_scaled_alpha(mano_theme_body_text, fade);

    // The splash prints the truncated integer the original showed, with no
    // rounding, so a bar still reading 99% never claims to be finished.
    bar.round_percent = false;

    mano_progress_bar_paint(draw, text, track, fraction, &bar);
}

// Appends one text's code points to a heap block that grows with them.
static mano_status_t collect_into(uint32_t **points, size_t *count,
                                  size_t *capacity, const char *text,
                                  size_t size) {
    const mano_codepoints_result_t part = mano_locale_codepoints_of(text, size);

    if (part.status != MANO_OK) {
        return part.status;
    }

    if (*count + part.count > *capacity) {
        size_t wanted = *capacity == 0 ? part.count : *capacity;

        while (wanted < *count + part.count) {
            wanted *= 2U;
        }

        uint32_t *grown =
            (uint32_t *)realloc(*points, wanted * sizeof(uint32_t));

        if (grown == NULL) {
            free(part.points);
            return MANO_ERR_ALLOC;
        }

        *points = grown;
        *capacity = wanted;
    }

    if (part.count > 0) {
        memcpy(*points + *count, part.points, part.count * sizeof(uint32_t));
        *count += part.count;
    }

    free(part.points);
    return MANO_OK;
}

static int compare_code_points(const void *left, const void *right) {
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;

    if (a < b) {
        return -1;
    }

    if (a > b) {
        return 1;
    }

    return 0;
}

mano_codepoints_result_t mano_splash_codepoints(void) {
    const mano_locale_t *locale = mano_locale_instance();

    uint32_t *points = NULL;
    size_t count = 0;
    size_t capacity = 0;

    mano_status_t status = MANO_OK;

    // The three stage titles in whatever the active language prints them, then
    // the digits and percent sign the percentage label needs.
    const char *keys[] = {
        mano_i18n_embedded_key_migrateFromOldVersion,
        mano_i18n_embedded_key_shaderCompiling,
        mano_i18n_embedded_key_fontBaking,
    };

    for (size_t index = 0; index < 3 && status == MANO_OK; ++index) {
        const char *translated =
            mano_locale_tr(locale, keys[index], strlen(keys[index]));

        if (translated != NULL) {
            status = collect_into(&points, &count, &capacity, translated,
                                  strlen(translated));
        }
    }

    if (status == MANO_OK) {
        status = collect_into(&points, &count, &capacity, PERCENT_ALPHABET,
                              sizeof(PERCENT_ALPHABET) - 1);
    }

    if (status != MANO_OK) {
        free(points);
        return (mano_codepoints_result_t){status, NULL, 0};
    }

    if (count > 1) {
        qsort(points, count, sizeof(uint32_t), compare_code_points);
    }

    // One pass drops the duplicates the three titles and the alphabet share.
    size_t unique = 0;

    for (size_t index = 0; index < count; ++index) {
        if (unique == 0 || points[index] != points[unique - 1]) {
            points[unique] = points[index];
            ++unique;
        }
    }

    return (mano_codepoints_result_t){MANO_OK, points, unique};
}
