#include "manotete/game/ui/play_player_table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/play_shared.h"

const char *mano_play_player_table_ping_text(uint32_t ping, const char *buffer,
                                             size_t capacity) {
    if (buffer == NULL || capacity == 0U) {
        return "";
    }

    const mano_text_result_t result =
        mano_locale_format(mano_locale_instance(), "pingValue", (int)ping);

    if (result.status == MANO_OK && result.text != NULL) {
        snprintf(buffer, capacity, "%s", result.text);
        free(result.text);
    } else {
        free(result.text);
        snprintf(buffer, capacity, "%u", (unsigned)ping);
    }

    return buffer;
}

void mano_play_player_table_draw_head(const mano_frame_t *frame,
                                      mano_rect_t row,
                                      mano_play_table_columns_t columns,
                                      float opacity) {
    float x = row.x;

    for (size_t index = 0; index < columns.count; ++index) {
        const float width = columns.widths[index];
        const bool right = (int)index >= columns.left_count;
        const char *label = columns.labels[index];

        mano_play_label(
            frame, (mano_rect_t){.x = x, .y = row.y, .w = width, .h = row.h},
            label, strlen(label), (int)MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            right ? MANO_TEXT_ALIGN_RIGHT : MANO_TEXT_ALIGN_LEFT);

        x += width;
    }
}

float *mano_play_player_table_columns(mano_play_player_table_width_t width,
                                      float out[4]) {
    if (out == NULL) {
        return NULL;
    }

    if (!width.include_action) {
        out[0] = width.row * 0.4F;
        out[1] = width.row * 0.4F;
        out[2] = width.row * 0.2F;
        out[3] = 0.0F;
        return out;
    }

    const float text = fmaxf(0.0F, width.row - width.action);
    const float player = text * 0.4286F;
    const float character = text * 0.3810F;

    out[0] = player;
    out[1] = character;
    out[2] = text - player - character;
    out[3] = width.action;
    return out;
}

void mano_play_player_table_draw_row(mano_frame_t *frame, mano_rect_t row,
                                     const float widths[4],
                                     mano_play_player_row_text_t text,
                                     float opacity) {
    const mano_text_style_t style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_PLAY_TABLE_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const char *cells[3] = {
        text.player != NULL ? text.player : "",
        text.character != NULL ? text.character : "",
        text.ping != NULL ? text.ping : "",
    };

    float x = row.x;

    for (size_t index = 0; index < 3U; ++index) {
        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), cells[index],
            strlen(cells[index]),
            (mano_rect_t){.x = x, .y = row.y, .w = widths[index], .h = row.h},
            &style);

        x += widths[index];
    }
}
