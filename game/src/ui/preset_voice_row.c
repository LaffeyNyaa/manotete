#include "manotete/game/ui/preset_voice_row.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"

#define LABEL_MAX_SHARE 0.34F
#define LABEL_GAP 10.0F
#define BUTTON_GAP 8.0F

static const char *file_name(const char *path, size_t size, size_t *name_size) {
    if (path == NULL || size == 0) {
        *name_size = 0;
        return "";
    }

    size_t slash = size;

    for (size_t index = size; index > 0; --index) {
        if (path[index - 1] == '/' || path[index - 1] == '\\') {
            slash = index;
            break;
        }
    }

    *name_size = size - slash;
    return path + slash;
}

float mano_preset_voice_row_label_share(const mano_frame_t *frame,
                                        mano_rect_t pane) {
    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_SMALL_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const char *name_key =
        mano_locale_tr(mano_locale_instance(), "presetsName", 11);

    const char *voice_key =
        mano_locale_tr(mano_locale_instance(), "presetsVoice", 12);

    const float widest = fmaxf(
        mano_text_engine_measure(
            engine, name_key, name_key != NULL ? strlen(name_key) : 0, &style),
        mano_text_engine_measure(engine, voice_key,
                                 voice_key != NULL ? strlen(voice_key) : 0,
                                 &style));

    if (pane.w <= 0.0F) {
        return 0.0F;
    }

    const float share = (widest + LABEL_GAP) / pane.w;

    return share > LABEL_MAX_SHARE ? LABEL_MAX_SHARE
                                   : (share < 0.0F ? 0.0F : share);
}

mano_preset_voice_boxes_t
mano_preset_voice_row_measure_boxes(const mano_frame_t *frame,
                                    mano_rect_t control, float voice_top) {
    const char *import_key =
        mano_locale_tr(mano_locale_instance(), "commonImport", 12);

    const char *remove_key =
        mano_locale_tr(mano_locale_instance(), "scriptVoiceDelete", 17);

    const char *play_key =
        mano_locale_tr(mano_locale_instance(), "presetsVoicePlay", 16);

    const char *stop_key =
        mano_locale_tr(mano_locale_instance(), "presetsVoiceStop", 16);

    const mano_button_metrics_t metrics = {MANO_THEME_BODY_SIZE, 14.0F,
                                           MANO_ROW_HEIGHT};

    const float import_width =
        mano_screen_button_width(frame, import_key,
                                 import_key != NULL ? strlen(import_key) : 0,
                                 metrics) +
        MANO_PRESETS_SIDE_BUTTON_EXTRA;

    const float remove_width =
        mano_screen_button_width(frame, remove_key,
                                 remove_key != NULL ? strlen(remove_key) : 0,
                                 metrics) +
        MANO_PRESETS_SIDE_BUTTON_EXTRA;

    const float play_width =
        fmaxf(mano_screen_button_width(frame, play_key,
                                       play_key != NULL ? strlen(play_key) : 0,
                                       metrics),
              mano_screen_button_width(frame, stop_key,
                                       stop_key != NULL ? strlen(stop_key) : 0,
                                       metrics)) +
        MANO_PRESETS_SIDE_BUTTON_EXTRA;

    const float row_left = control.x;
    const float row_right = mano_rect_right(control);

    const float group =
        play_width + import_width + remove_width + (BUTTON_GAP * 2.0F);

    const bool wrap = control.w < group + BUTTON_GAP;
    const float group_left = fmaxf(row_left, row_right - group);

    const float button_top =
        wrap ? voice_top + MANO_ROW_HEIGHT + BUTTON_GAP : voice_top;

    mano_preset_voice_boxes_t boxes;

    boxes.play =
        (mano_rect_t){group_left, button_top, play_width, MANO_ROW_HEIGHT};

    boxes.import_box = (mano_rect_t){mano_rect_right(boxes.play) + BUTTON_GAP,
                                     button_top, import_width, MANO_ROW_HEIGHT};

    boxes.remove = (mano_rect_t){mano_rect_right(boxes.import_box) + BUTTON_GAP,
                                 button_top, remove_width, MANO_ROW_HEIGHT};

    boxes.display = (mano_rect_t){
        row_left,
        voice_top,
        wrap ? control.w : fmaxf(0.0F, boxes.play.x - row_left - BUTTON_GAP),
        MANO_ROW_HEIGHT,
    };

    boxes.block_height =
        wrap ? (MANO_ROW_HEIGHT * 2.0F) + BUTTON_GAP : MANO_ROW_HEIGHT;

    return boxes;
}

void mano_preset_voice_row_draw_display(const mano_frame_t *frame,
                                        mano_rect_t display_box,
                                        const char *voice, size_t voice_size,
                                        float alpha) {
    if (display_box.w <= 0.0F) {
        return;
    }

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_push_clip(draw, display_box);

    const char *label = NULL;
    size_t label_size = 0;

    if (voice == NULL || voice_size == 0) {
        label = mano_locale_tr(mano_locale_instance(), "presetsVoiceNone", 16);
        label_size = label != NULL ? strlen(label) : 0;
    } else {
        label = file_name(voice, voice_size, &label_size);
    }

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, display_box.h, MANO_FONT_FACE_BODY);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), display_box,
                                   label, label_size, &style);

    mano_draw_list_pop_clip(draw);
}

void mano_preset_voice_row_draw_buttons(
    const mano_frame_t *frame, const mano_preset_voice_boxes_t *boxes,
    bool has_voice, bool previewing, float alpha, bool ready,
    const mano_preset_voice_actions_t *actions) {
    const char *play_key = previewing ? "presetsVoiceStop" : "presetsVoicePlay";

    const char *play_label =
        mano_locale_tr(mano_locale_instance(), play_key, strlen(play_key));

    const char *import_label =
        mano_locale_tr(mano_locale_instance(), "commonImport", 12);

    const char *remove_label =
        mano_locale_tr(mano_locale_instance(), "scriptVoiceDelete", 17);

    const mano_button_style_t play_style = {
        false, false, !has_voice || !ready, 0, MANO_TEXT_ALIGN_CENTER,
        alpha, 1.0F,
    };

    const mano_button_style_t import_style = {
        false, false, !ready, 0, MANO_TEXT_ALIGN_CENTER, alpha, 1.0F,
    };

    const mano_button_style_t remove_style = play_style;

    mano_button_widget_t *buttons = mano_frame_buttons(frame);

    if (mano_button_widget_button(
            buttons, mano_widget_key("preset-voice-play", 17), boxes->play,
            play_label, play_label != NULL ? strlen(play_label) : 0,
            &play_style) &&
        actions != NULL && actions->play != NULL) {
        actions->play(actions->user);
    }

    if (mano_button_widget_button(
            buttons, mano_widget_key("preset-voice-import", 19),
            boxes->import_box, import_label,
            import_label != NULL ? strlen(import_label) : 0, &import_style) &&
        actions != NULL && actions->import_voice != NULL) {
        actions->import_voice(actions->user);
    }

    if (mano_button_widget_button(
            buttons, mano_widget_key("preset-voice-remove", 19), boxes->remove,
            remove_label, remove_label != NULL ? strlen(remove_label) : 0,
            &remove_style) &&
        actions != NULL && actions->remove_voice != NULL) {
        actions->remove_voice(actions->user);
    }
}

mano_text_result_t mano_preset_voice_row_preview_key(const char *character_id,
                                                     size_t index,
                                                     const char *voice,
                                                     size_t voice_size) {
    mano_text_result_t result = {MANO_ERR_ALLOC, NULL};
    const size_t id_size = character_id != NULL ? strlen(character_id) : 0;
    char digits[32];
    const int written = snprintf(digits, sizeof(digits), "%zu", index);
    const size_t digits_size = written > 0 ? (size_t)written : 0;

    char *text = malloc(id_size + digits_size + voice_size + 3U);

    if (text == NULL) {
        return result;
    }

    size_t at = 0;

    if (id_size > 0) {
        memcpy(text + at, character_id, id_size);
        at += id_size;
    }

    text[at++] = '\n';
    memcpy(text + at, digits, digits_size);
    at += digits_size;
    text[at++] = '\n';

    if (voice_size > 0 && voice != NULL) {
        memcpy(text + at, voice, voice_size);
        at += voice_size;
    }

    text[at] = '\0';
    result.status = MANO_OK;
    result.text = text;
    return result;
}
