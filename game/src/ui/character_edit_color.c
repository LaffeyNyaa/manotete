#include "manotete/game/ui/character_edit_color.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/screen.h"

#define CHANNEL_LABEL_WIDTH 24.0F
#define CHANNEL_INPUT_WIDTH 76.0F
#define CHANNEL_GAP 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static bool parse_channel(const char *text, int *out) {
    if (text == NULL || *text < '0' || *text > '9') {
        return false;
    }

    int value = 0;

    for (const char *cursor = text; *cursor != '\0'; ++cursor) {
        if (*cursor < '0' || *cursor > '9') {
            return false;
        }

        value = (value * 10) + (*cursor - '0');

        if (value > 255) {
            return false;
        }
    }

    *out = value;
    return true;
}

void mano_character_edit_draw_color_channels(const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             const mano_character_state_t *view,
                                             mano_character_t *entry,
                                             mano_rect_t control, float top) {
    const char *labels[3] = {TR("colorRed"), TR("colorGreen"), TR("colorBlue")};
    mano_text_buffer_t *buffers[3] = {&view->red, &view->green, &view->blue};
    bool changed = false;
    float x = control.x + CHANNEL_LABEL_WIDTH;

    for (size_t index = 0U; index < 3U; ++index) {
        const mano_rect_t box = {
            .x = x, .y = top, .w = CHANNEL_INPUT_WIDTH, .h = MANO_ROW_HEIGHT};

        const mano_widget_id_t id =
            mano_widget_key_index("char-channel", 12, index);

        const mano_text_input_result_t result = mano_screen_text_field(
            frame, id, box, buffers[index], 3U, 1.0F, MANO_TEXT_CHARSET_DIGITS);

        if (result.changed) {
            int value = 0;

            if (parse_channel(buffers[index]->data, &value)) {
                if (entry->color[index] != (uint8_t)value) {
                    entry->color[index] = (uint8_t)value;
                    changed = true;
                }

                const char *invalid = TR("characterColorInvalid");

                if (strcmp(mano_game_character_editor(game)->message,
                           invalid) == 0) {
                    mano_game_character_editor(game)->message[0] = '\0';
                }
            } else {
                const char *invalid = TR("characterColorInvalid");

                snprintf(mano_game_character_editor(game)->message,
                         MANO_GAME_MESSAGE_CAPACITY, "%s", invalid);

                mano_character_edit_tint_input_text(frame, id, box);
            }
        }

        x += CHANNEL_INPUT_WIDTH + CHANNEL_LABEL_WIDTH + CHANNEL_GAP;
    }

    if (changed) {
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    x = control.x;

    for (size_t index = 0U; index < 3U; ++index) {
        const char *label = labels[index];
        const size_t label_size = label != NULL ? strlen(label) : 0U;
        const float center_x = x + (CHANNEL_LABEL_WIDTH * 0.5F);

        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_SMALL_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_LEFT,
            0.0F, MANO_FONT_FACE_BODY);

        const float width =
            mano_text_engine_measure(
                mano_surface_painter_text(mano_frame_surfaces(frame)), label,
                label_size, &style) +
            4.0F;

        mano_screen_label(frame,
                          (mano_rect_t){.x = center_x - (width * 0.5F),
                                        .y = top,
                                        .w = width,
                                        .h = MANO_ROW_HEIGHT},
                          label, label_size, MANO_THEME_SMALL_SIZE,
                          mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);

        x += CHANNEL_LABEL_WIDTH + CHANNEL_INPUT_WIDTH + CHANNEL_GAP;
    }
}
