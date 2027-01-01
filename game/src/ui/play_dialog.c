#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_dialog_chat_row.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"

#define MANO_PLAY_DIALOG_PADDING_X 22.0F
#define MANO_PLAY_DIALOG_PADDING_TOP 10.0F
#define MANO_PLAY_DIALOG_PADDING_BOTTOM 16.0F
#define MANO_PLAY_DIALOG_RADIUS 14.0F
#define MANO_PLAY_DIALOG_SPEAKER_HEIGHT 34.0F
#define MANO_PLAY_DIALOG_CHAT_HEIGHT 38.0F
#define MANO_PLAY_DIALOG_CHAT_GAP 8.0F
#define MANO_PLAY_DIALOG_CHAT_MARGIN 10.0F
#define MANO_PLAY_DIALOG_CHAT_PADDING 8.0F
#define MANO_PLAY_DIALOG_CHAT_MINIMUM_WIDTH 120.0F
#define MANO_PLAY_DIALOG_EXPRESSION_MINIMUM 112.0F
#define MANO_PLAY_DIALOG_EXPRESSION_MAXIMUM 240.0F
#define MANO_PLAY_DIALOG_TONE_MINIMUM 96.0F
#define MANO_PLAY_DIALOG_TONE_MAXIMUM 200.0F
#define MANO_PLAY_DIALOG_SEND_MINIMUM 110.0F
#define MANO_PLAY_DIALOG_CHAT_FACE_ALPHA 0.5F
#define MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING                                   \
    ((MANO_THEME_STROKE * 2.0F) + 24.0F)
#define MANO_PLAY_DIALOG_CHAT_SEND_SHARE 0.42F

static float play_chat_row_gaps(const mano_play_chat_row_measure_t *plan) {
    return (plan->has_preset ? 1.0F : 0.0F) + (plan->has_tone ? 1.0F : 0.0F) +
           2.0F;
}

static float play_chat_row_span(const mano_play_chat_row_measure_t *plan,
                                bool tight) {
    const float controls =
        (tight ? plan->preset.tight : plan->preset.width) +
        (tight ? plan->tone.tight : plan->tone.width) +
        (tight ? plan->expression.tight : plan->expression.width) +
        (tight ? plan->send.tight : plan->send.width);

    return controls + (MANO_PLAY_DIALOG_CHAT_GAP * play_chat_row_gaps(plan));
}

static mano_play_chat_row_widths_t
play_chat_row_widths_for(mano_rect_t content,
                         const mano_play_chat_row_measure_t *plan) {
    const float room = content.w - MANO_PLAY_DIALOG_CHAT_MINIMUM_WIDTH;

    if (room >= play_chat_row_span(plan, false)) {
        return (mano_play_chat_row_widths_t){
            .preset = plan->preset.width,
            .tone = plan->tone.width,
            .expression = plan->expression.width,
            .send = plan->send.width,
            .wrapped = false,
        };
    }

    if (room >= play_chat_row_span(plan, true)) {
        return (mano_play_chat_row_widths_t){
            .preset = plan->preset.tight,
            .tone = plan->tone.tight,
            .expression = plan->expression.tight,
            .send = plan->send.tight,
            .wrapped = false,
        };
    }

    return (mano_play_chat_row_widths_t){.wrapped = true};
}

static void play_fill_chat_label_widths(mano_play_chat_row_t *row) {
    row->preset_label =
        fmaxf(1.0F, row->preset.w - MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING);

    row->tone_label =
        fmaxf(1.0F, row->tone.w - MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING);

    row->expression_label =
        fmaxf(1.0F, row->expression.w - MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING);

    row->send_label =
        fmaxf(1.0F, row->send.w - MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING);
}

static mano_play_chat_row_t
play_layout_wrapped_chat_row(mano_rect_t content, float row_top,
                             const mano_play_chat_row_measure_t *plan) {
    mano_play_chat_row_t row = {
        .preset_text = plan->preset.text,
        .tone_text = plan->tone.text,
        .expression_text = plan->expression.text,
        .send_text = plan->send.text,
        .wrapped = true,
    };

    const float send_width = fmaxf(
        plan->send.tight,
        fminf(plan->send.width, content.w * MANO_PLAY_DIALOG_CHAT_SEND_SHARE));

    row.send = (mano_rect_t){
        mano_rect_right(content) - send_width,
        row_top,
        send_width,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    row.input = (mano_rect_t){
        content.x,
        row_top,
        fmaxf(1.0F, row.send.x - MANO_PLAY_DIALOG_CHAT_GAP - content.x),
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    const float second_top =
        row_top + MANO_PLAY_DIALOG_CHAT_HEIGHT + MANO_PLAY_DIALOG_CHAT_GAP;

    const float switches = (plan->has_preset ? 1.0F : 0.0F) +
                           (plan->has_tone ? 1.0F : 0.0F) + 1.0F;

    const float spare = fmaxf(
        1.0F, content.w - (MANO_PLAY_DIALOG_CHAT_GAP * (switches - 1.0F)));

    const float wanted =
        plan->preset.width + plan->tone.width + plan->expression.width;

    const float scale = wanted > spare ? spare / wanted : 1.0F;
    float x = content.x;

    row.preset = (mano_rect_t){
        x,
        second_top,
        plan->preset.width * scale,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    if (plan->has_preset) {
        x = mano_rect_right(row.preset) + MANO_PLAY_DIALOG_CHAT_GAP;
    }

    row.tone = (mano_rect_t){
        x,
        second_top,
        plan->tone.width * scale,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    if (plan->has_tone) {
        x = mano_rect_right(row.tone) + MANO_PLAY_DIALOG_CHAT_GAP;
    }

    row.expression = (mano_rect_t){
        x,
        second_top,
        plan->expression.width * scale,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    play_fill_chat_label_widths(&row);
    return row;
}

static mano_play_chat_row_t
play_layout_single_chat_row(mano_rect_t content, float row_top,
                            const mano_play_chat_row_measure_t *plan,
                            const mano_play_chat_row_widths_t *widths) {
    mano_play_chat_row_t row = {
        .preset_text = plan->preset.text,
        .tone_text = plan->tone.text,
        .expression_text = plan->expression.text,
        .send_text = plan->send.text,
    };

    row.input = (mano_rect_t){
        content.x,
        row_top,
        content.w - (MANO_PLAY_DIALOG_CHAT_GAP * play_chat_row_gaps(plan)) -
            widths->preset - widths->tone - widths->expression - widths->send,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    float x = mano_rect_right(row.input) + MANO_PLAY_DIALOG_CHAT_GAP;

    row.preset = (mano_rect_t){
        x,
        row_top,
        widths->preset,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    if (plan->has_preset) {
        x = mano_rect_right(row.preset) + MANO_PLAY_DIALOG_CHAT_GAP;
    }

    row.tone = (mano_rect_t){
        x,
        row_top,
        widths->tone,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    if (plan->has_tone) {
        x = mano_rect_right(row.tone) + MANO_PLAY_DIALOG_CHAT_GAP;
    }

    row.expression = (mano_rect_t){
        x,
        row_top,
        widths->expression,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    row.send = (mano_rect_t){
        mano_rect_right(row.expression) + MANO_PLAY_DIALOG_CHAT_GAP,
        row_top,
        widths->send,
        MANO_PLAY_DIALOG_CHAT_HEIGHT,
    };

    play_fill_chat_label_widths(&row);
    return row;
}

static mano_play_chat_row_t
play_layout_chat_row(mano_rect_t content, float row_top,
                     const mano_play_chat_row_measure_t *plan,
                     const mano_play_chat_row_widths_t *widths) {
    return widths->wrapped
               ? play_layout_wrapped_chat_row(content, row_top, plan)
               : play_layout_single_chat_row(content, row_top, plan, widths);
}

static const char *play_elided_label(mano_play_view_t *view,
                                     mano_frame_t *frame, const char *label,
                                     float width) {
    char *shortened = NULL;

    if (mano_play_elided(frame, label, strlen(label), MANO_THEME_BODY_SIZE,
                         width, &shortened) == MANO_OK &&
        shortened != NULL) {
        (void)mano_play_text_set(&mano_play_view_state(view)->elided_label,
                                 shortened, strlen(shortened));

        free(shortened);
    }

    return mano_play_text_cstr(&mano_play_view_state(view)->elided_label);
}

const char *mano_play_view_self_expression_label(mano_play_view_t *view,
                                                 const mano_game_t *game,
                                                 size_t *size) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *fallback = mano_play_tr("playExpressionSwitch");

    (void)mano_play_text_set(&state->expression_label, fallback,
                             strlen(fallback));

    const mano_play_room_t *room = mano_game_active_play_room_const(game);
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);
    *size = strlen(fallback);

    if (room == NULL || driver == NULL ||
        mano_play_driver_observer_mode(driver)) {
        return mano_play_text_cstr(&state->expression_label);
    }

    const mano_play_player_t *self = mano_play_room_self_const(room);

    if (self == NULL || self->character.expressions.count == 0U) {
        return mano_play_text_cstr(&state->expression_label);
    }

    const uint32_t current = mano_play_rules_current_expression(self);

    if (current >= self->character.expressions.count) {
        return mano_play_text_cstr(&state->expression_label);
    }

    const char *name = self->character.expressions.items[current].name;

    if (name != NULL && name[0] != '\0') {
        (void)mano_play_text_set(&state->expression_label, name, strlen(name));
        *size = state->expression_label.size;
    }

    return mano_play_text_cstr(&state->expression_label);
}

const char *mano_play_view_self_tone_label(mano_play_view_t *view,
                                           size_t *size) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *label = mano_tts_tone_label(state->tone);
    (void)mano_play_text_set(&state->tone_label, label, strlen(label));
    *size = state->tone_label.size;
    return mano_play_text_cstr(&state->tone_label);
}

const char *mano_play_view_send_label(mano_play_view_t *view,
                                      const mano_game_t *game, size_t *size) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *fallback = mano_play_tr("playSpeak");
    (void)mano_play_text_set(&state->send_label, fallback, strlen(fallback));
    *size = state->send_label.size;
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver == NULL) {
        return mano_play_text_cstr(&state->send_label);
    }

    const uint32_t remaining =
        mano_play_driver_cooldown_remaining(driver, (uint64_t)SDL_GetTicks());

    if (remaining == 0U) {
        return mano_play_text_cstr(&state->send_label);
    }

    const mano_text_result_t cooldown =
        mano_locale_format(mano_locale_instance(), "playSpeakCooldown",
                           (int)((remaining + 999U) / 1000U));

    if (cooldown.text != NULL) {
        (void)mano_play_text_set(&state->send_label, cooldown.text,
                                 strlen(cooldown.text));

        *size = state->send_label.size;
        free(cooldown.text);
    }

    return mano_play_text_cstr(&state->send_label);
}

void mano_play_view_advance_dialog_type(mano_play_view_t *view,
                                        const mano_frame_t *frame,
                                        const mano_play_room_t *room,
                                        mano_widget_id_t scroll_id) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (!room->dialog_active) {
        if (state->dialog_generation != 0U ||
            state->dialog_typer.length != 0U) {
            state->dialog_generation = 0U;
            mano_typewriter_reset(&state->dialog_typer, 0U);
            mano_scroll_widget_reset(mano_frame_scrolling(frame), scroll_id);
        }

        return;
    }

    if (state->dialog_generation != room->dialog_generation) {
        state->dialog_generation = room->dialog_generation;
        const char *text = room->dialog_text != NULL ? room->dialog_text : "";

        mano_typewriter_reset(&state->dialog_typer,
                              mano_utf8_count(text, strlen(text)));

        mano_scroll_widget_reset(mano_frame_scrolling(frame), scroll_id);
    }

    mano_typewriter_advance(
        &state->dialog_typer,
        mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
}

mano_play_chat_row_measure_t
mano_play_view_measure_chat_row(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame,
                                mano_play_chat_row_controls_t controls) {
    mano_play_chat_row_measure_t plan = {
        .has_tone = controls.tone,
        .has_preset = controls.preset,
    };

    const mano_text_style_t style =
        mano_play_measure_style(MANO_THEME_BODY_SIZE);

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    size_t size = 0U;

    const char *expression =
        mano_play_view_self_expression_label(view, game, &size);

    plan.expression.text =
        mano_text_engine_measure(engine, expression, size, &style);

    plan.expression.tight =
        plan.expression.text + MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING;

    plan.expression.width =
        fminf(fmaxf(plan.expression.tight, MANO_PLAY_DIALOG_EXPRESSION_MINIMUM),
              MANO_PLAY_DIALOG_EXPRESSION_MAXIMUM);

    const char *speak = mano_play_view_send_label(view, game, &size);
    plan.send.text = mano_text_engine_measure(engine, speak, size, &style);
    plan.send.tight = plan.send.text + MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING;
    plan.send.width = fmaxf(MANO_PLAY_DIALOG_SEND_MINIMUM, plan.send.tight);

    if (controls.tone) {
        const char *tone = mano_play_view_self_tone_label(view, &size);
        plan.tone.text = mano_text_engine_measure(engine, tone, size, &style);
        plan.tone.tight = plan.tone.text + MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING;

        plan.tone.width =
            fminf(fmaxf(plan.tone.tight, MANO_PLAY_DIALOG_TONE_MINIMUM),
                  MANO_PLAY_DIALOG_TONE_MAXIMUM);
    }

    if (controls.preset) {
        const char *preset = mano_play_tr("playPreset");

        plan.preset.text =
            mano_text_engine_measure(engine, preset, strlen(preset), &style);

        plan.preset.width =
            plan.preset.text + MANO_PLAY_DIALOG_CHAT_BUTTON_PADDING;

        plan.preset.tight = plan.preset.width;
    }

    return plan;
}

void mano_play_view_draw_preset_button(mano_play_view_t *view,
                                       const mano_frame_t *frame,
                                       const mano_play_driver_t *driver,
                                       const mano_play_chat_row_t *row) {
    const char *preset = mano_play_tr("playPreset");
    const size_t preset_size = strlen(preset);
    const char *shown = preset;
    size_t shown_size = preset_size;

    if (row->preset_text > row->preset_label) {
        shown = play_elided_label(view, frame, preset, row->preset_label);
    }

    const mano_button_style_t style = {
        .font_size = MANO_THEME_BODY_SIZE,
        .face_alpha = MANO_PLAY_DIALOG_CHAT_FACE_ALPHA,
        .disabled = driver == NULL || !mano_play_driver_can_speak(driver),
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-preset", sizeof("play-preset") - 1U),
            row->preset, shown, shown_size, &style)) {
        mano_play_view_close_menus(view);
        mano_play_view_state(view)->menus.preset_open = true;
    }
}

void mano_play_view_draw_tone_button(mano_play_view_t *view,
                                     const mano_frame_t *frame,
                                     const mano_play_chat_row_t *row) {
    size_t size = 0U;
    const char *tone = mano_play_view_self_tone_label(view, &size);
    const char *shown = tone;

    if (row->tone_text > row->tone_label) {
        shown = play_elided_label(view, frame, tone, row->tone_label);
    }

    const mano_button_style_t style = {
        .font_size = MANO_THEME_BODY_SIZE,
        .face_alpha = MANO_PLAY_DIALOG_CHAT_FACE_ALPHA,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-tone", sizeof("play-tone") - 1U), row->tone,
            shown, size, &style)) {
        mano_play_view_close_menus(view);
        mano_play_view_state(view)->menus.tone_open = true;
    }
}

void mano_play_view_draw_expression_button(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           const mano_play_chat_row_t *row) {
    size_t size = 0U;

    const char *expression =
        mano_play_view_self_expression_label(view, game, &size);

    const char *shown = expression;

    if (row->expression_text > row->expression_label) {
        shown =
            play_elided_label(view, frame, expression, row->expression_label);
    }

    const mano_button_style_t style = {
        .font_size = MANO_THEME_BODY_SIZE,
        .face_alpha = MANO_PLAY_DIALOG_CHAT_FACE_ALPHA,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-expression", sizeof("play-expression") - 1U),
            row->expression, shown, size, &style)) {
        mano_play_view_close_menus(view);
        mano_play_view_state(view)->menus.expression_open = true;
    }
}

void mano_play_view_draw_send_button(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_play_driver_t *driver,
                                     const mano_play_chat_row_t *row) {
    size_t size = 0U;
    const char *speak = mano_play_view_send_label(view, game, &size);
    const char *shown = speak;

    if (row->send_text > row->send_label) {
        shown = play_elided_label(view, frame, speak, row->send_label);
    }

    const mano_play_view_state_t *state = mano_play_view_state_const(view);
    const char *chat = mano_play_text_cstr(&state->chat);

    const mano_button_style_t style = {
        .primary = true,
        .face_alpha = MANO_PLAY_DIALOG_CHAT_FACE_ALPHA,
        .disabled = state->chat.size == 0U ||
                    mano_utf8_count(chat, state->chat.size) >
                        MANO_PLAY_CHAT_MAX_CHARACTERS ||
                    driver == NULL || !mano_play_driver_can_speak(driver),
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-send", sizeof("play-send") - 1U), row->send,
            shown, size, &style)) {
        mano_play_view_send_play_chat(view, game);
    }
}

static void play_draw_chat_controls(mano_play_view_t *view, mano_game_t *game,
                                    mano_frame_t *frame, mano_rect_t content,
                                    float row_top,
                                    const mano_play_chat_row_measure_t *plan,
                                    const mano_play_chat_row_widths_t *widths,
                                    mano_play_chat_row_controls_t controls) {
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    const mano_play_chat_row_t row =
        play_layout_chat_row(content, row_top, plan, widths);

    (void)mano_text_field_widget_text_input(
        mano_frame_text_fields(frame),
        mano_widget_key("play-chat", sizeof("play-chat") - 1U), row.input,
        &mano_play_view_state(view)->chat, 0U, false, 1.0F,
        MANO_TEXT_CHARSET_ANY);

    if (controls.preset) {
        mano_play_view_draw_preset_button(view, frame, driver, &row);
    }

    if (controls.tone) {
        mano_play_view_draw_tone_button(view, frame, &row);
    }

    mano_play_view_draw_expression_button(view, game, frame, &row);
    mano_play_view_draw_send_button(view, game, frame, driver, &row);
}

static mano_dialogue_style_t play_dialogue_style(const mano_play_room_t *room) {
    const mano_dialogue_style_t style = {
        .radius = MANO_PLAY_DIALOG_RADIUS,
        .padding_x = MANO_PLAY_DIALOG_PADDING_X,
        .padding_top = MANO_PLAY_DIALOG_PADDING_TOP,
        .padding_bottom = MANO_PLAY_DIALOG_PADDING_BOTTOM,
        .name_gap = 0.0F,
        .name_height = MANO_PLAY_DIALOG_SPEAKER_HEIGHT,
        .name_size = 24,
        .text_size = 20,
        .text_line_height = 26.0F,
        .name_line_height = MANO_PLAY_DIALOG_SPEAKER_HEIGHT,
        .scroll_gutter = MANO_SCROLL_GUTTER,
        .speaker_tint = {room->dialog_color[0], room->dialog_color[1],
                         room->dialog_color[2], 255U},
        .opacity = 1.0F,
        .panel = false,
        .text_shadow = true,
    };

    return style;
}

void mano_play_view_draw_play_dialog(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame) {
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);
    const mano_dialogue_style_t style = play_dialogue_style(room);
    const mano_rect_t box = mano_play_dialogue_box(frame);
    const mano_rect_t content = mano_dialogue_panel(frame, box, &style);

    // A playback hides every control a player could reach, so the dialog box
    // drops its input row exactly as it does for an observer.
    const bool observer = room->script.active || driver == NULL ||
                          mano_play_driver_observer_mode(driver);

    const mano_play_chat_row_controls_t controls = {
        .tone = mano_play_dialog_chat_row_tone_available(game, room),
        .preset = mano_play_dialog_chat_row_preset_available(game, room),
    };

    if (!controls.tone) {
        mano_play_view_state(view)->tone = MANO_TTS_TONE_DEFAULT;
        mano_play_view_state(view)->menus.tone_open = false;
    }

    const mano_play_chat_row_measure_t plan =
        mano_play_view_measure_chat_row(view, game, frame, controls);

    const mano_play_chat_row_widths_t widths =
        play_chat_row_widths_for(content, &plan);

    // The dialog box keeps its fixed height, so a row that needs a second
    // line for the switches takes the dp out of the text rather than off the
    // screen.
    const float row_height =
        widths.wrapped
            ? (MANO_PLAY_DIALOG_CHAT_HEIGHT * 2.0F) + MANO_PLAY_DIALOG_CHAT_GAP
            : MANO_PLAY_DIALOG_CHAT_HEIGHT;

    const float text_area_bottom =
        observer ? mano_rect_bottom(content)
                 : mano_rect_bottom(content) -
                       (row_height + MANO_PLAY_DIALOG_CHAT_PADDING +
                        MANO_THEME_STROKE);

    float text_bottom = text_area_bottom - MANO_PLAY_DIALOG_CHAT_MARGIN;

    if (!observer) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            (mano_rect_t){
                content.x,
                text_area_bottom,
                content.w,
                MANO_THEME_STROKE,
            },
            mano_play_chat_divider);
    }

    mano_play_dialog_chat_row_draw_voice_notice(room, frame, content,
                                                &text_bottom);

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-dialog-scroll", sizeof("play-dialog-scroll") - 1U);

    mano_play_view_advance_dialog_type(view, frame, room, scroll_id);

    const char *speaker =
        room->dialog_active && room->dialog_speaker_name != NULL
            ? room->dialog_speaker_name
            : "";

    const char *utterance = room->dialog_active && room->dialog_text != NULL
                                ? room->dialog_text
                                : "";

    mano_dialogue_body(frame, content, text_bottom,
                       (mano_dialogue_lines_t){
                           .speaker = speaker,
                           .speaker_size = strlen(speaker),
                           .text = utterance,
                           .text_size = strlen(utterance),
                       },
                       &mano_play_view_state(view)->dialog_typer, &style,
                       scroll_id);

    if (observer) {
        return;
    }

    play_draw_chat_controls(view, game, frame, content,
                            text_area_bottom + MANO_THEME_STROKE +
                                MANO_PLAY_DIALOG_CHAT_PADDING,
                            &plan, &widths, controls);
}
