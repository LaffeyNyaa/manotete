#include "manotete/engine/ui/text_area_editor.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/scalar.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_history.h"
#include "manotete/engine/ui/text_area_key_handler.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"

static const float DOUBLE_CLICK_WINDOW = 0.35F;

typedef struct {
    mano_frame_t *frame;
    mano_rect_t box;
} mano_text_scroll_claim_t;

struct mano_text_area_editor {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
    mano_text_field_widget_t *fields;
    mano_text_area_history_t *history;
    const mano_text_layout_t *layout;
    const char *layout_text;
    size_t layout_text_size;
    mano_text_area_session_t *session;
    mano_text_scroll_claim_t *claims;
    size_t claim_count;
    size_t claim_capacity;
};

static void refresh_layout(mano_text_area_editor_t *editor) {
    const mano_text_area_session_t *session = editor->session;

    if (editor->layout != NULL && editor->layout_text == session->text->data &&
        editor->layout_text_size == session->text->size) {
        return;
    }

    if (editor->layout != NULL) {
        mano_text_engine_release_layout(
            mano_surface_painter_text(editor->painter), editor->layout);

        editor->layout = NULL;
    }

    editor->layout = mano_text_engine_layout(
        mano_surface_painter_text(editor->painter), session->text->data,
        session->text->size, &session->style, session->content.w);

    editor->layout_text = session->text->data;
    editor->layout_text_size = session->text->size;
}

static void release_layout(mano_text_area_editor_t *editor) {
    if (editor->layout != NULL) {
        mano_text_engine_release_layout(
            mano_surface_painter_text(editor->painter), editor->layout);

        editor->layout = NULL;
        editor->layout_text = NULL;
        editor->layout_text_size = 0U;
    }
}

static void publish_scroll_claim(void *userdata) {
    mano_text_scroll_claim_t *claim = (mano_text_scroll_claim_t *)userdata;

    mano_pointer_input_set_text_scroll_area(mano_frame_pointer(claim->frame),
                                            claim->box);
}

static mano_text_scroll_claim_t *
claim_scroll_area(mano_text_area_editor_t *editor, mano_rect_t box) {
    if (editor->claim_count >= editor->claim_capacity) {
        const size_t grown =
            editor->claim_capacity == 0U ? 8U : editor->claim_capacity * 2U;

        mano_text_scroll_claim_t *items = (mano_text_scroll_claim_t *)realloc(
            editor->claims, grown * sizeof(mano_text_scroll_claim_t));

        if (items == NULL) {
            return NULL;
        }

        editor->claims = items;
        editor->claim_capacity = grown;
    }

    mano_text_scroll_claim_t *claim = &editor->claims[editor->claim_count++];
    claim->frame = editor->frame;
    claim->box = box;

    return claim;
}

static void prepare(mano_text_area_editor_t *editor) {
    mano_text_area_session_t *session = editor->session;
    mano_widget_state_t *state = session->state;
    mano_focus_state_t *focus = mano_frame_focus(editor->frame);

    session->hot = mano_frame_hot(editor->frame, session->box);

    session->focused =
        session->enabled && mano_focus_state_focus_id(focus) == session->id &&
        mano_focus_state_interactive(focus) && !mano_focus_state_blocked(focus);

    if (!session->enabled) {
        if (mano_focus_state_focus_id(focus) == session->id) {
            mano_focus_state_set_focus_id(focus, 0U);
        }

        state->anchor = state->caret;
        state->dragging = false;
        state->click_timer = 0.0F;
    }

    mano_text_edit_buffer_drop_idle_selection(state, session->focused);
    session->content = mano_text_content_box(session->box);

    mano_text_engine_t *engine = mano_surface_painter_text(editor->painter);

    session->line = mano_text_engine_line_height(engine, &session->style);
    session->row_step = session->line + session->style.line_gap;
}

static void handle_pointer(mano_text_area_editor_t *editor) {
    mano_text_area_session_t *session = editor->session;
    mano_widget_state_t *state = session->state;
    mano_frame_t *frame = editor->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);
    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);
    const mano_point_t mouse = mano_pointer_input_mouse(pointer);

    if (session->enabled && session->hot && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0U) {
        const bool double_click = state->click_timer > 0.0F;
        state->click_timer = DOUBLE_CLICK_WINDOW;
        mano_widget_begin_pointer_edit(frame, session->id, state);
        session->clicked = true;
        refresh_layout(editor);

        if (double_click) {
            const mano_text_row_position_t position =
                mano_text_area_pointer_position(
                    mano_surface_painter_text(editor->painter), editor->layout,
                    &session->style, session->content, state->scroll_shown,
                    session->row_step, mouse);

            size_t begin = 0U;
            size_t end = 0U;

            if (mano_text_area_word_at(editor->layout, session->text->data,
                                       session->text->size, position, &begin,
                                       &end)) {
                state->anchor = begin;
                state->caret = end;
            }
        } else {
            state->caret = mano_text_area_offset_at_pointer(
                mano_surface_painter_text(editor->painter), editor->layout,
                session->text->data, session->text->size, &session->style,
                session->content, state->scroll_shown, session->row_step,
                mouse);

            state->anchor = state->caret;
        }

        session->moved = true;
    }

    mano_widget_update_drag_latch(frame, session->id, state, session->enabled);

    if (session->enabled && state->dragging && buttons.down &&
        mano_focus_state_pressed_id(focus) == session->id) {
        refresh_layout(editor);

        state->caret = mano_text_area_offset_at_pointer(
            mano_surface_painter_text(editor->painter), editor->layout,
            session->text->data, session->text->size, &session->style,
            session->content, state->scroll_shown, session->row_step, mouse);

        session->moved = true;
    }

    mano_widget_release_pointer_edit(frame, session->id, state);
}

static mano_widget_id_t bar_id(mano_widget_id_t id) { return (id * 31U) + 7U; }

static void handle_bar(mano_text_area_editor_t *editor) {
    if (editor->layout == NULL) {
        return;
    }

    mano_text_area_session_t *session = editor->session;
    mano_widget_state_t *state = session->state;
    mano_frame_t *frame = editor->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);
    const mano_widget_id_t thumb_id = bar_id(session->id);
    mano_widget_state_t *bar = mano_frame_state(frame, thumb_id);

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const float maximum = mano_scalar_max_float(0.0F, editor->layout->height -
                                                          session->content.h);

    if (maximum <= 0.0F) {
        bar->dragging = false;
        return;
    }

    const mano_scroll_metrics_t metrics =
        mano_scroll_metrics_for(session->content, editor->layout->height);

    if (bar->dragging && !mano_widget_pointer_held(frame)) {
        bar->dragging = false;
    }

    const bool bar_hot =
        mano_frame_scrollbar_hot(frame, metrics, session->enabled);

    if (bar_hot && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0U) {
        // The thumb owns the press under its own id, not the area's: every
        // caret path keys off the area id and the drag latch, so a distinct id
        // lets a thumb press claim the pointer without also dragging the
        // selection or dropping the caret onto the bar.
        mano_focus_state_set_pressed_id(focus, thumb_id);
        mano_focus_state_set_focus_clicked(focus, true);

        const float top =
            mano_scroll_metrics_bar_y(metrics, state->scroll_shown);

        if (mouse.y >= top && mouse.y < top + metrics.bar_height) {
            bar->dragging = true;
            bar->scroll_grab = mouse.y - top;
        } else {
            const bool above = mouse.y < top;
            state->scroll += above ? -metrics.view.h : metrics.view.h;
        }
    }

    if (bar->dragging) {
        mano_focus_state_set_touch_capture(focus, session->id);

        if (metrics.range > 0.0F) {
            state->scroll = mano_scroll_metrics_drag_target(
                metrics, mouse.y - bar->scroll_grab);

            state->scroll_shown = state->scroll;
        }
    }
}

static void handle_scroll(mano_text_area_editor_t *editor) {
    if (editor->layout == NULL) {
        return;
    }

    mano_text_area_session_t *session = editor->session;
    mano_widget_state_t *state = session->state;
    mano_frame_t *frame = editor->frame;
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const float maximum = mano_scalar_max_float(0.0F, editor->layout->height -
                                                          session->content.h);

    const mano_wheel_state_t wheel = mano_pointer_input_wheel(pointer);
    const mano_touch_gesture_t touch = mano_pointer_input_touch(pointer);

    const bool bar_dragging =
        mano_frame_state(frame, bar_id(session->id))->dragging;

    if (session->focused && session->hot && !bar_dragging &&
        wheel.step != 0.0F && !wheel.used && maximum > 0.0F) {
        state->scroll -= wheel.step * MANO_WHEEL_STEP;
        mano_pointer_input_set_wheel_used(pointer, true);
    }

    if (session->focused && session->hot && !bar_dragging && touch.panning &&
        !mano_widget_finger_taken(frame, session->id) && maximum > 0.0F) {
        state->scroll -= touch.pan_delta.y;
    }

    if (session->focused && maximum > 0.0F) {
        // Publish now for any region drawn after this area in the same frame,
        // and queue the popup so an enclosing region, which drew before it,
        // still sees the claim on the next frame.
        mano_pointer_input_set_text_scroll_area(pointer, session->box);

        mano_text_scroll_claim_t *claim =
            claim_scroll_area(editor, session->box);

        if (claim != NULL) {
            mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                             publish_scroll_claim, claim);
        }
    }

    if (session->focused && session->moved) {
        const size_t row = mano_text_row_at(editor->layout, session->text->data,
                                            session->text->size, state->caret)
                               .row;

        const float top = (float)row * session->row_step;

        if (top < state->scroll) {
            state->scroll = top;
        } else if (top + session->row_step >
                   state->scroll + session->content.h) {
            state->scroll = top + session->row_step - session->content.h;
        }
    }

    state->scroll = state->scroll < 0.0F
                        ? 0.0F
                        : (state->scroll > maximum ? maximum : state->scroll);

    state->scroll_shown =
        state->scroll_shown < 0.0F
            ? 0.0F
            : (state->scroll_shown > maximum ? maximum : state->scroll_shown);

    if (fabsf(state->scroll_shown - state->scroll) < MANO_SCROLL_SNAP) {
        state->scroll_shown = state->scroll;
    } else {
        state->scroll_shown = mano_anim_ease(
            state->scroll_shown, (mano_anim_ease_motion_t){
                                     .target = state->scroll,
                                     .delta_time = mano_frame_metrics_dt(
                                         mano_frame_metrics_of(frame)),
                                     .rate = MANO_SCROLL_RATE,
                                 });
    }
}

static mano_text_style_t visible_style(const mano_text_area_editor_t *editor) {
    mano_text_style_t visible = editor->session->style;

    visible.tint =
        mano_color_scaled_alpha(mano_theme_body_text, editor->session->alpha);

    return visible;
}

static void draw_rows(mano_text_area_editor_t *editor,
                      mano_caret_paint_t paint) {
    if (editor->layout == NULL) {
        return;
    }

    const mano_text_area_session_t *session = editor->session;
    const mano_widget_state_t *state = session->state;
    const mano_rect_t content = session->content;
    mano_text_engine_t *engine = mano_surface_painter_text(editor->painter);

    if (paint.selecting) {
        const mano_text_selection_t span =
            mano_selection_span(state->caret, state->anchor);

        mano_row_byte_spans_t spans = {NULL, 0U, 0U};

        if (mano_row_byte_spans(editor->layout, session->text->data,
                                session->text->size, &spans) == MANO_OK) {
            float row_top = content.y - state->scroll_shown;

            for (size_t row = 0U; row < editor->layout->count; ++row) {
                const mano_text_row_t *line = &editor->layout->items[row];

                const size_t row_begin = row < spans.count
                                             ? spans.items[row].begin
                                             : session->text->size;

                const size_t row_end = row < spans.count ? spans.items[row].end
                                                         : session->text->size;

                float from = 0.0F;

                if (span.begin > row_begin) {
                    const size_t local = span.begin <= row_end
                                             ? span.begin - row_begin
                                             : line->size;

                    from = span.begin <= row_end
                               ? mano_text_engine_caret_offset(
                                     engine, line->text, line->size,
                                     &session->style,
                                     local < line->size ? local : line->size)
                               : content.w;
                }

                float to = 0.0F;

                if (span.end > row_end) {
                    to = content.w;
                } else if (span.end > row_begin) {
                    const size_t local = span.end - row_begin;

                    to = mano_text_engine_caret_offset(
                        engine, line->text, line->size, &session->style,
                        local < line->size ? local : line->size);
                }

                if (to > from) {
                    mano_draw_list_fill(
                        mano_surface_painter_draw(editor->painter),
                        (mano_rect_t){
                            .x = content.x + from,
                            .y = row_top,
                            .w = to - from,
                            .h = session->row_step,
                        },
                        mano_color_scaled_alpha(mano_theme_selection,
                                                session->alpha));
                }

                row_top += session->row_step;
            }
        }

        free(spans.items);
    }

    const mano_text_style_t style = visible_style(editor);

    (void)mano_text_engine_draw(engine,
                                mano_surface_painter_draw(editor->painter),
                                session->text->data, session->text->size,
                                (mano_rect_t){
                                    .x = content.x,
                                    .y = content.y - state->scroll_shown,
                                    .w = content.w,
                                    .h = editor->layout->height,
                                },
                                &style);
}

static void draw_overlay(mano_text_area_editor_t *editor,
                         mano_caret_paint_t paint) {
    if (editor->layout == NULL) {
        return;
    }

    const mano_text_area_session_t *session = editor->session;
    const mano_widget_state_t *state = session->state;
    const mano_rect_t content = session->content;
    const mano_text_style_t style = visible_style(editor);

    const mano_text_caret_spot_t spot = mano_text_area_caret_spot_of(
        mano_surface_painter_text(editor->painter), editor->layout,
        session->text->data, session->text->size, &session->style,
        (mano_text_row_grid_t){
            .first_top = content.y - state->scroll_shown,
            .row_step = session->row_step,
        },
        state->caret);

    size_t composition_size = 0U;

    const char *composition = mano_keyboard_input_composition(
        mano_frame_keys(editor->frame), &composition_size);

    if (composition_size > 0U) {
        (void)mano_text_engine_draw(
            mano_surface_painter_text(editor->painter),
            mano_surface_painter_draw(editor->painter), composition,
            composition_size,
            (mano_rect_t){
                .x = content.x + spot.x,
                .y = spot.top,
                .w = content.w - spot.x > 0.0F ? content.w - spot.x : 0.0F,
                .h = session->line,
            },
            &style);
    }

    const mano_rect_t caret_box = {
        .x = content.x + spot.x,
        .y = spot.top,
        .w = 1.0F,
        .h = session->row_step,
    };

    if (session->focused) {
        mano_text_field_widget_publish_focus(editor->fields, session->id,
                                             session->box, caret_box);
    }

    mano_surface_painter_draw_caret(editor->painter, caret_box, paint.blink,
                                    session->alpha);
}

mano_text_area_editor_t *
mano_text_area_editor_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter,
                             mano_text_field_widget_t *fields) {
    if (frame == NULL || painter == NULL || fields == NULL) {
        return NULL;
    }

    mano_text_area_editor_t *editor =
        (mano_text_area_editor_t *)calloc(1U, sizeof(mano_text_area_editor_t));

    if (editor == NULL) {
        return NULL;
    }

    editor->frame = frame;
    editor->painter = painter;
    editor->fields = fields;
    editor->history = mano_text_area_history_create();

    if (editor->history == NULL) {
        mano_text_area_editor_destroy(editor);
        return NULL;
    }

    return editor;
}

void mano_text_area_editor_destroy(mano_text_area_editor_t *editor) {
    if (editor == NULL) {
        return;
    }

    release_layout(editor);
    mano_text_area_history_destroy(editor->history);
    free(editor->claims);
    free(editor);
}

void mano_text_area_editor_bind(mano_text_area_editor_t *editor,
                                mano_text_area_session_t *session) {
    if (editor != NULL) {
        release_layout(editor);
        editor->session = session;
        mano_text_area_history_bind(editor->history, session);
    }
}

const mano_text_layout_t *
mano_text_area_editor_layout(const mano_text_area_editor_t *editor) {
    return editor == NULL ? NULL : editor->layout;
}

void mano_text_area_editor_record(mano_text_area_editor_t *editor) {
    mano_text_area_history_record(editor != NULL ? editor->history : NULL);
}

mano_status_t mano_text_area_editor_insert(mano_text_area_editor_t *editor,
                                           const char *incoming,
                                           size_t incoming_size) {
    return mano_text_area_history_insert(
        editor != NULL ? editor->history : NULL, incoming, incoming_size);
}

bool mano_text_area_editor_erase_selection(mano_text_area_editor_t *editor) {
    return mano_text_area_history_erase_selection(
        editor != NULL ? editor->history : NULL);
}

void mano_text_area_editor_replay(mano_text_area_editor_t *editor,
                                  bool forward) {
    mano_text_area_history_replay(editor != NULL ? editor->history : NULL,
                                  forward);
}

bool mano_text_area_editor_history_synced(mano_text_area_editor_t *editor) {
    return mano_text_area_history_synced(editor != NULL ? editor->history
                                                        : NULL);
}

void mano_text_area_editor_move_to(mano_text_area_editor_t *editor,
                                   size_t offset, bool extend) {
    if (editor == NULL || editor->session == NULL) {
        return;
    }

    mano_text_area_session_t *session = editor->session;

    const size_t clamped =
        offset > session->text->size ? session->text->size : offset;

    session->state->caret = clamped;

    if (!extend) {
        session->state->anchor = clamped;
    }

    session->moved = true;
}

void mano_text_area_editor_handle_keys(mano_text_area_editor_t *editor) {
    if (editor == NULL || editor->session == NULL) {
        return;
    }

    mano_text_area_key_handler_run(editor, editor->frame, editor->painter,
                                   editor->session);
}

mano_text_input_result_t
mano_text_area_editor_run(mano_text_area_editor_t *editor) {
    mano_text_input_result_t empty = {false, false, false};

    if (editor == NULL || editor->session == NULL) {
        return empty;
    }

    editor->claim_count = 0U;
    release_layout(editor);

    mano_text_area_session_t *session = editor->session;
    mano_widget_state_t *state = session->state;

    const float dt =
        mano_frame_metrics_dt(mano_frame_metrics_of(editor->frame));

    state->click_timer = mano_scalar_max_float(0.0F, state->click_timer - dt);

    mano_text_edit_buffer_clamp_text_offsets(session->text->data,
                                             session->text->size, state);

    prepare(editor);

    size_t typed_size = 0U;

    (void)mano_keyboard_input_text_input(mano_frame_keys(editor->frame),
                                         &typed_size);

    session->typed = typed_size > 0U;

    refresh_layout(editor);
    handle_bar(editor);
    handle_pointer(editor);

    // A click or drag can change the text length, so refresh the cached rows
    // before the key handler walks them.
    refresh_layout(editor);
    mano_text_area_editor_handle_keys(editor);
    refresh_layout(editor);
    handle_scroll(editor);

    const mano_caret_paint_t paint =
        mano_widget_caret_paint_of(editor->frame, state, session->focused,
                                   session->clicked, session->typed);

    mano_text_field_widget_frame(editor->fields, session->box, state,
                                 session->focused, session->enabled,
                                 session->alpha);

    mano_draw_list_t *draw = mano_surface_painter_draw(editor->painter);

    mano_draw_list_push_clip(draw, session->content);
    draw_rows(editor, paint);
    draw_overlay(editor, paint);
    mano_draw_list_pop_clip(draw);

    const mano_scroll_metrics_t bar = mano_scroll_metrics_for(
        session->content,
        editor->layout != NULL ? editor->layout->height : 0.0F);

    if (bar.maximum > 0.0F) {
        mano_widget_state_t *bar_state =
            mano_frame_state(editor->frame, bar_id(session->id));

        const bool hot =
            mano_frame_scrollbar_hot(editor->frame, bar, session->enabled);

        mano_surface_painter_draw_scrollbar(editor->painter, bar_state, bar,
                                            (mano_scrollbar_view_t){
                                                .offset = state->scroll_shown,
                                                .alpha = session->alpha,
                                            },
                                            hot, bar_state->dragging);
    }

    if (session->result.changed) {
        mano_text_area_history_refresh_text(state, session->text);
    }

    const mano_text_input_result_t result = session->result;
    release_layout(editor);

    return result;
}
