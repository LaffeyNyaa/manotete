#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_history_measure.h"
#include "manotete/game/ui/play_history_voice.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_HISTORY_TEXT_SIZE 20
#define MANO_PLAY_HISTORY_TEXT_LINE 26.0F
#define MANO_PLAY_HISTORY_SMALL_SIZE 14
#define MANO_PLAY_HISTORY_SMALL_LINE 18.0F

static void play_stop_stale_history_voice(mano_play_view_t *view,
                                          mano_game_t *game) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (state->history_view.voice_utterance != 0U &&
        (driver == NULL || !state->history_view.open ||
         !mano_play_driver_history_voice_playing(driver))) {
        if (driver != NULL) {
            mano_play_driver_stop_history_voice(driver);
        }

        state->history_view.voice_utterance = 0U;
    }
}

void mano_play_view_draw_history_block(mano_play_view_t *view,
                                       const mano_frame_t *frame,
                                       mano_rect_t body,
                                       const mano_play_history_paint_t *paint,
                                       const mano_play_history_line_t *entry,
                                       const mano_play_history_block_t *block,
                                       float record_top) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float piece_y = record_top + block->offset;

    const mano_text_style_t *speaker_style =
        entry->distant ? &paint->distant_style : &paint->body_style;

    const mano_text_style_t *line_style =
        entry->name == NULL || entry->name[0] == '\0' ? &paint->small_style
                                                      : speaker_style;

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const char *text = block->text != NULL ? block->text : "";

    const mano_rect_t text_box = {
        body.x,
        piece_y,
        paint->text_width,
        block->text_height,
    };

    mano_text_engine_draw((mano_text_engine_t *)engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          text, strlen(text), text_box, line_style);

    if (block->notice != NULL) {
        const float notice_y =
            piece_y + block->text_height + MANO_PLAY_HISTORY_NOTICE_GAP;

        const mano_rect_t notice_box = {
            body.x,
            notice_y,
            paint->text_width,
            block->height - block->text_height - MANO_PLAY_HISTORY_NOTICE_GAP,
        };

        mano_text_engine_draw(
            (mano_text_engine_t *)engine,
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            block->notice, strlen(block->notice), notice_box,
            &paint->small_style);
    }

    if (block->utterance == 0U || paint->driver == NULL) {
        return;
    }

    const bool playing =
        state->history_view.voice_utterance == block->utterance;

    const bool enabled = mano_play_driver_history_voice_available(
        paint->driver, block->utterance);

    const char *label = playing ? paint->stop_label : paint->play_label;

    const float label_width =
        mano_play_button_width(frame, label, strlen(label));

    const float button_height =
        fminf(MANO_PLAY_HISTORY_VOICE_BUTTON_HEIGHT, block->height);

    const mano_rect_t box = {
        body.x + paint->text_width + MANO_PLAY_HISTORY_VOICE_COLUMN_GAP +
            (paint->column_width - label_width),
        piece_y + fmaxf(0.0F, (block->height - button_height) * 0.5F),
        label_width,
        button_height,
    };

    const mano_widget_id_t id = mano_widget_key_index(
        "play-history-voice", sizeof("play-history-voice") - 1U,
        block->utterance);

    if (!mano_play_history_voice_draw(frame, body, id, box, label,
                                      strlen(label), enabled, paint->opacity)) {
        return;
    }

    if (playing) {
        mano_play_driver_stop_history_voice(paint->driver);
        state->history_view.voice_utterance = 0U;
        return;
    }

    if (enabled) {
        mano_play_driver_play_history_voice(paint->driver, block->utterance);
        state->history_view.voice_utterance = block->utterance;
    }
}

void mano_play_view_draw_history_row(
    mano_play_view_t *view, const mano_frame_t *frame, mano_rect_t body,
    const mano_play_history_paint_t *paint,
    const mano_play_history_line_t *entry,
    const mano_play_history_layout_entry_t *measured, float y) {
    const float entry_height = measured->entry_height;

    if (y + entry_height < body.y || y > mano_rect_bottom(body)) {
        return;
    }

    const bool broadcast = entry->name == NULL || entry->name[0] == '\0';
    const float name_height = broadcast ? 0.0F : MANO_PLAY_HISTORY_NAME_HEIGHT;

    const mano_color_t name_tint =
        entry->distant
            ? mano_color_scaled_alpha(mano_theme_secondary, paint->opacity)
            : mano_color_scaled_alpha(
                  (mano_color_t){
                      entry->color[0],
                      entry->color[1],
                      entry->color[2],
                      255U,
                  },
                  paint->opacity);

    mano_text_style_t name_style = mano_make_text_style(
        22, name_tint, MANO_TEXT_ALIGN_LEFT, MANO_PLAY_HISTORY_NAME_HEIGHT,
        MANO_FONT_FACE_TITLE);

    name_style.ellipsis = true;

    const char *name = broadcast ? "" : entry->name;

    const mano_rect_t name_box = {
        body.x,
        y,
        paint->text_width,
        MANO_PLAY_HISTORY_NAME_HEIGHT,
    };

    mano_text_engine_draw((mano_text_engine_t *)mano_surface_painter_text(
                              mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          name, strlen(name), name_box, &name_style);

    const float record_top = y + name_height;

    for (size_t index = 0U; index < measured->blocks.count; ++index) {
        mano_play_view_draw_history_block(view, frame, body, paint, entry,
                                          &measured->blocks.items[index],
                                          record_top);
    }

    mano_play_history_voice_draw_restored(frame, body, paint, entry, measured,
                                          y);
}

static float play_prepare_history_layout(mano_play_view_t *view,
                                         mano_game_t *game, mano_frame_t *frame,
                                         float opacity, mano_rect_t body,
                                         mano_play_history_paint_t *paint) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    mano_text_style_t body_style = mano_make_text_style(
        MANO_PLAY_HISTORY_TEXT_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_PLAY_HISTORY_TEXT_LINE, MANO_FONT_FACE_BODY);

    body_style.wrap = true;
    mano_text_style_t distant_style = body_style;
    distant_style.tint = mano_color_scaled_alpha(mano_theme_secondary, opacity);

    mano_text_style_t small_style = mano_make_text_style(
        MANO_PLAY_HISTORY_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_PLAY_HISTORY_SMALL_LINE,
        MANO_FONT_FACE_BODY);

    small_style.wrap = true;

    const char *text_notice = mano_play_tr("playHistoryAiTextNotice");
    const char *voice_notice = mano_play_tr("playHistoryAiVoiceNotice");

    const char *text_voice_notice =
        mano_play_tr("playHistoryAiTextVoiceNotice");

    const char *play_label = mano_play_tr("playHistoryPlay");
    const char *stop_label = mano_play_tr("playHistoryStop");

    const float play_width =
        mano_play_button_width(frame, play_label, strlen(play_label));

    const float stop_width =
        mano_play_button_width(frame, stop_label, strlen(stop_label));

    const float column_width = fmaxf(play_width, stop_width);

    const float text_width =
        fmaxf(1.0F, body.w - MANO_SCROLL_GUTTER - column_width -
                        MANO_PLAY_HISTORY_VOICE_COLUMN_GAP);

    const mano_locale_t *locale = mano_locale_instance();
    const char *language = mano_locale_language(locale);

    const mano_play_history_notices_t notices = {
        .text = text_notice,
        .voice = voice_notice,
        .text_voice = text_voice_notice,
    };

    mano_play_history_measure_refresh(room, frame, &state->history_view.layout,
                                      &body_style, &small_style, text_width,
                                      language, strlen(language), &notices);

    *paint = (mano_play_history_paint_t){
        .driver = mano_game_active_play_driver_const(game),
        .opacity = opacity,
        .text_width = text_width,
        .column_width = column_width,
        .play_width = play_width,
        .play_label = play_label,
        .stop_label = stop_label,
        .body_style = body_style,
        .distant_style = distant_style,
        .small_style = small_style,
    };

    float content_height = 0.0F;

    for (size_t index = 0U; index < state->history_view.layout.entries.count;
         ++index) {
        content_height +=
            state->history_view.layout.entries.items[index].entry_height;
    }

    return content_height;
}

void mano_play_view_draw_history(mano_play_view_t *view, mano_game_t *game,
                                 mano_frame_t *frame, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const mano_rect_t body = mano_play_overlay_body(frame);
    play_stop_stale_history_voice(view, game);

    if (room->history.count == 0U) {
        const char *empty = mano_play_tr("playNoHistory");
        (void)mano_play_empty_state(frame, body, empty, strlen(empty), opacity);
        return;
    }

    mano_play_history_paint_t paint;

    const float content_height =
        play_prepare_history_layout(view, game, frame, opacity, body, &paint);

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-history-scroll", sizeof("play-history-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    const mano_play_history_layout_view_t *layout = &state->history_view.layout;
    float y = body.y - offset;

    for (size_t index = 0U; index < room->history.count; ++index) {
        const mano_play_history_layout_entry_t *measured =
            &layout->entries.items[index];

        mano_play_view_draw_history_row(view, frame, body, &paint,
                                        &room->history.items[index], measured,
                                        y);

        y += measured->entry_height;
    }

    if (opacity < 1.0F && layout->entries.count > 0U) {
        const mano_play_history_layout_entry_t *newest =
            &layout->entries.items[layout->entries.count - 1U];

        const mano_rect_t item = {
            body.x,
            y - newest->entry_height,
            paint.text_width,
            newest->entry_height,
        };

        mano_scroll_widget_reveal(mano_frame_scrolling(frame), scroll_id, body,
                                  content_height, item);
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);
}
