#include "manotete/game/ui/recording_info_view.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/recording_wall_clock.h"
#include "manotete/game/ui/screen.h"

#define MANO_RECORDING_INFO_LINES 5U

void mano_recording_info_view_draw_thumbnail(const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             mano_rect_t box, const char *path,
                                             size_t path_size, float opacity) {
    const float alpha = fminf(1.0F, fmaxf(0.0F, opacity));
    mano_asset_cache_t *assets = mano_game_assets(game);

    const mano_texture_id_t texture =
        path == NULL || path_size == 0U || assets == NULL
            ? MANO_TEXTURE_NONE
            : mano_asset_cache_texture(assets, path, path_size);

    float aspect = 1.0F;

    if (texture != MANO_TEXTURE_NONE) {
        const mano_pixel_size_t size =
            mano_renderer_texture_size(mano_game_gpu(game), texture);

        if (size.width > 0 && size.height > 0) {
            aspect = (float)size.width / (float)size.height;
        }
    }

    const mano_card_face_look_t look = {
        .tint = mano_theme_control,
        .has_border = true,
        .border = mano_theme_border,
        .image = texture,
        .image_aspect = aspect,
        .fit = MANO_CARD_FIT_COVER,
        .image_dim = 1.0F,
        .opacity = alpha,
    };

    const mano_card_geometry_t geometry =
        mano_card_geometry_for(box, MANO_THEME_CARD_RADIUS);

    mano_card_surface_draw_face(frame, &geometry, &look);

    if (texture == MANO_TEXTURE_NONE) {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "loadingTitle",
                           sizeof("loadingTitle") - 1U);

        mano_screen_label(frame, box, label, label == NULL ? 0U : strlen(label),
                          18,
                          mano_color_scaled_alpha(mano_theme_secondary, alpha),
                          MANO_TEXT_ALIGN_CENTER);
    }
}

static const char *mano_recording_info_label(size_t index) {
    static const char *const keys[MANO_RECORDING_INFO_LINES] = {
        "labelRoom",        "mapName",           "recordingStartTime",
        "recordingEndTime", "recordingDuration",
    };

    return keys[index];
}

static const char *mano_recording_info_value(size_t index,
                                             const mano_recording_info_t *entry,
                                             char **owned) {
    *owned = NULL;

    switch (index) {
    case 0:
        return entry->meta.room_name == NULL ? "" : entry->meta.room_name;
    case 1:
        return entry->meta.map_name == NULL ? "" : entry->meta.map_name;

    case 2: {
        const char *text = mano_recording_wall_clock_text(
            mano_recording_wall_clock_instance(), entry->meta.start_ms);

        return text == NULL ? "" : text;
    }

    case 3: {
        const char *text = mano_recording_wall_clock_text(
            mano_recording_wall_clock_instance(), entry->meta.end_ms);

        return text == NULL ? "" : text;
    }

    default: {
        const uint64_t total_seconds = entry->meta.duration_ms / 1000ULL;

        const mano_text_result_t formatted = mano_locale_format(
            mano_locale_instance(), "recordingDurationValue",
            (int)(total_seconds / 60ULL), (int)(total_seconds % 60ULL));

        if (formatted.status != MANO_OK) {
            return "";
        }

        *owned = formatted.text;
        return formatted.text;
    }
    }
}

void mano_recording_info_view_draw_details(const mano_frame_t *frame,
                                           mano_rect_t area,
                                           const mano_recording_info_t *entry,
                                           float opacity) {
    const float alpha = fminf(1.0F, fmaxf(0.0F, opacity));
    const float step = MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

    const float lines = (float)MANO_RECORDING_INFO_LINES +
                        (entry->meta.recovered ? 1.0F : 0.0F);

    const float content_height = (lines * step) - MANO_FORM_ROW_GAP;

    const mano_widget_id_t scroll_id =
        mano_widget_key("recording-details", sizeof("recording-details") - 1U);

    /* A short landscape window cannot fit five detail rows under the
       thumbnail, so the row band scrolls inside the panel instead of losing
       its last lines below the play button. */
    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, area, content_height);

    const float width = mano_scroll_content_width(area, content_height);

    for (size_t i = 0U; i < MANO_RECORDING_INFO_LINES; ++i) {
        const float top = area.y - offset + ((float)i * step);

        if (top + MANO_ROW_HEIGHT < area.y || top > mano_rect_bottom(area)) {
            continue;
        }

        const mano_rect_t band = {
            .x = area.x, .y = top, .w = width, .h = MANO_ROW_HEIGHT};

        const char *key = mano_recording_info_label(i);

        const char *label =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        const mano_row_boxes_t row = mano_form_field_row_begin(
            frame, &(mano_form_field_row_t){
                       .area = band,
                       .top = top,
                       .share = {.value = 0.0F},
                       .label = label,
                       .label_size = label == NULL ? 0U : strlen(label),
                       .opacity = alpha,
                       .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
                   });

        char *owned = NULL;
        const char *text = mano_recording_info_value(i, entry, &owned);

        mano_text_style_t style = mano_make_text_style(
            18, mano_color_scaled_alpha(mano_theme_body_text, alpha),
            MANO_TEXT_ALIGN_LEFT, row.control.h, MANO_FONT_FACE_BODY);

        style.ellipsis = true;

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), text,
            strlen(text), row.control, &style);

        free(owned);
    }

    if (entry->meta.recovered) {
        const float top =
            area.y - offset + ((float)MANO_RECORDING_INFO_LINES * step);

        if (top + MANO_RECORDING_RECOVERED_HEIGHT >= area.y &&
            top <= mano_rect_bottom(area)) {
            const char *label =
                mano_locale_tr(mano_locale_instance(), "recordingRecovered",
                               sizeof("recordingRecovered") - 1U);

            mano_screen_label(
                frame,
                (mano_rect_t){.x = area.x,
                              .y = top,
                              .w = width,
                              .h = MANO_RECORDING_RECOVERED_HEIGHT},
                label, label == NULL ? 0U : strlen(label), 16,
                mano_color_scaled_alpha(mano_theme_secondary, alpha),
                MANO_TEXT_ALIGN_LEFT);
        }
    }

    mano_scroll_widget_area_end(
        mano_frame_scrolling(frame), scroll_id, area,
        (mano_scroll_view_t){.content_height = content_height,
                             .offset = offset},
        alpha);
}
