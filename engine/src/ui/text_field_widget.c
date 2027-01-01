#include "manotete/engine/ui/text_field_widget.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/scalar.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_text_field_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
};

// U+2022 BULLET is the glyph a password field prints for each code point.
static const char BULLET[] = "\xE2\x80\xA2";

// Bytes one bullet takes in the mask.
static const size_t BULLET_BYTES = 3U;

// Half the selection highlight's vertical overhang beyond the content box.
static const float SELECTION_OVERHANG = 2.0F;

// Width of the caret bar.
static const float CARET_WIDTH = 1.0F;

// Grows the password mask to `bytes` bullets, reusing the block the registry
// already owns in `state`; the registry frees it with the widget state.
static mano_status_t reserve_mask(mano_widget_state_t *state, size_t bytes) {
    if (state->mask_capacity >= bytes + 1U) {
        return MANO_OK;
    }

    const size_t grown =
        state->mask_capacity < 16U ? 16U : state->mask_capacity;

    size_t wanted = grown;

    while (wanted < bytes + 1U) {
        wanted *= 2U;
    }

    char *block = (char *)realloc(state->mask, wanted);

    if (block == NULL) {
        return MANO_ERR_ALLOC;
    }

    state->mask = block;
    state->mask_capacity = wanted;

    return MANO_OK;
}

// Rebuilds the bullet string only when the code point count changed, so an idle
// password field neither allocates nor rewrites its mask every frame.
// @return The number of bullets written, or the cached count; zero also when
// the mask cannot grow, leaving an empty mask behind rather than stale bullets.
static size_t refresh_password_mask(mano_widget_state_t *state,
                                    const char *text, size_t text_size) {
    const size_t codepoints =
        mano_utf8_codepoints_before(text, text_size, text_size);

    if (state->mask_codepoints == codepoints && codepoints > 0U &&
        state->mask != NULL) {
        return codepoints;
    }

    const size_t bytes = codepoints * BULLET_BYTES;

    if (reserve_mask(state, bytes) != MANO_OK) {
        state->mask_codepoints = 0U;
        state->mask_size = 0U;
        return 0U;
    }

    for (size_t index = 0U; index < codepoints; ++index) {
        memcpy(state->mask + (index * BULLET_BYTES), BULLET, BULLET_BYTES);
    }

    state->mask[bytes] = '\0';
    state->mask_size = bytes;
    state->mask_codepoints = codepoints;

    return codepoints;
}

// @return The byte offset in the painted string of the model offset `byte`.
static size_t shown_offset(bool password, const char *text, size_t text_size,
                           size_t byte) {
    if (!password) {
        return byte > text_size ? text_size : byte;
    }

    return mano_utf8_codepoints_before(text, text_size, byte) * BULLET_BYTES;
}

// @return The model offset in the text of the painted byte `shown_byte`.
static size_t text_offset(bool password, const char *text, size_t text_size,
                          size_t shown_byte) {
    if (!password) {
        return shown_byte > text_size ? text_size : shown_byte;
    }

    return mano_utf8_byte_at(text, text_size, shown_byte / BULLET_BYTES);
}

static size_t pointer_caret(mano_text_field_widget_t *widget,
                            const mano_widget_state_t *state,
                            mano_rect_t content, const char *shown,
                            size_t shown_size, const mano_text_style_t *style,
                            bool password, const char *text, size_t text_size) {
    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(widget->frame));

    const float local = mouse.x - content.x + state->scroll;

    const size_t shown_byte =
        mano_text_engine_caret_index(mano_surface_painter_text(widget->painter),
                                     shown, shown_size, style, local);

    return text_offset(password, text, text_size, shown_byte);
}

static void move_caret(uint32_t keycode, bool extend, mano_text_buffer_t *text,
                       mano_widget_state_t *state) {
    if (keycode == SDLK_LEFT) {
        state->caret = mano_utf8_previous(text->data, text->size, state->caret);
    } else if (keycode == SDLK_RIGHT) {
        state->caret = mano_utf8_next(text->data, text->size, state->caret);
    } else if (keycode == SDLK_HOME) {
        state->caret = 0U;
    } else {
        state->caret = text->size;
    }

    if (!extend) {
        state->anchor = state->caret;
    }
}

static void clipboard_key(const mano_key_event_t *key, mano_text_buffer_t *text,
                          mano_widget_state_t *state, size_t max_length,
                          mano_text_charset_t charset, bool *changed) {
    const mano_edit_command_t command = mano_edit_command_of(*key);

    switch (command) {
    case MANO_EDIT_COMMAND_SELECT_ALL:
        mano_text_edit_buffer_select_all(text->data, text->size, state);
        return;

    case MANO_EDIT_COMMAND_PASTE: {
        const mano_text_result_t pasted =
            mano_text_edit_buffer_clipboard_text();

        if (pasted.status == MANO_OK && pasted.text != NULL &&
            mano_text_edit_buffer_text_insert(
                text, &state->caret, &state->anchor, pasted.text,
                strlen(pasted.text), max_length, charset) == MANO_OK) {
            *changed = true;
        }

        free(pasted.text);
        return;
    }
    case MANO_EDIT_COMMAND_COPY:
    case MANO_EDIT_COMMAND_CUT:
        if (mano_text_edit_buffer_copy_selection(text->data, text->size,
                                                 state->caret,
                                                 state->anchor) == MANO_OK &&
            command == MANO_EDIT_COMMAND_CUT &&
            mano_text_edit_buffer_erase_selected_text(text, &state->caret,
                                                      &state->anchor)) {
            *changed = true;
        }

        return;
    default:
        return;
    }
}

static void apply_field_key(const mano_key_event_t *key,
                            mano_text_buffer_t *text,
                            mano_widget_state_t *state, size_t max_length,
                            mano_text_charset_t charset,
                            mano_text_input_result_t *result) {
    const bool extend = (key->modifiers & SDL_KMOD_SHIFT) != 0U;

    switch (key->keycode) {
    case SDLK_BACKSPACE:
        if (mano_text_edit_buffer_erase_backward(text, state)) {
            result->changed = true;
        }

        break;
    case SDLK_DELETE:
        if (mano_text_edit_buffer_erase_forward(text, state)) {
            result->changed = true;
        }

        break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
    case SDLK_HOME:
    case SDLK_END:
        move_caret(key->keycode, extend, text, state);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        result->submitted = true;
        break;
    default:
        clipboard_key(key, text, state, max_length, charset, &result->changed);
        break;
    }
}

static void edit_focused_field(mano_text_field_widget_t *widget, bool focused,
                               mano_text_buffer_t *text,
                               mano_widget_state_t *state, size_t max_length,
                               mano_text_charset_t charset,
                               mano_text_input_result_t *result) {
    if (!focused) {
        return;
    }

    result->focused = true;

    mano_keyboard_input_t *keys = mano_frame_keys(widget->frame);

    size_t composition_size = 0U;
    (void)mano_keyboard_input_composition(keys, &composition_size);

    // While an input method is composing, raw keys belong to the composition,
    // so the field only takes the committed text once it lands.
    if (composition_size == 0U) {
        size_t count = 0U;
        const mano_key_event_t *events = mano_keyboard_input_keys(keys, &count);

        for (size_t index = 0U; index < count; ++index) {
            apply_field_key(&events[index], text, state, max_length, charset,
                            result);
        }
    }

    size_t input_size = 0U;
    const char *input = mano_keyboard_input_text_input(keys, &input_size);

    if (input_size == 0U) {
        return;
    }

    if (mano_text_edit_buffer_text_insert(text, &state->caret, &state->anchor,
                                          input, input_size, max_length,
                                          charset) == MANO_OK) {
        result->changed = true;
    }

    mano_keyboard_input_clear_text_input(keys);
}

// Slides the visible window so the caret stays inside `width`, never scrolling
// past the start of the text.
static void follow_caret(mano_widget_state_t *state, float caret_x,
                         float width) {
    if (caret_x - state->scroll > width) {
        state->scroll = caret_x - width;
    }

    if (caret_x - state->scroll < 0.0F) {
        state->scroll = caret_x;
    }

    if (state->scroll < 0.0F) {
        state->scroll = 0.0F;
    }
}

static void paint_selection(mano_text_field_widget_t *widget,
                            const mano_widget_state_t *state,
                            mano_rect_t content, const char *shown,
                            size_t shown_size, const mano_text_style_t *style,
                            bool password, const char *text, size_t text_size,
                            float alpha) {
    const mano_text_selection_t span =
        mano_selection_span(state->caret, state->anchor);

    mano_text_engine_t *engine = mano_surface_painter_text(widget->painter);

    const float from = mano_text_engine_caret_offset(
        engine, shown, shown_size, style,
        shown_offset(password, text, text_size, span.begin));

    const float to = mano_text_engine_caret_offset(
        engine, shown, shown_size, style,
        shown_offset(password, text, text_size, span.end));

    mano_draw_list_fill(mano_surface_painter_draw(widget->painter),
                        (mano_rect_t){
                            .x = content.x + from - state->scroll,
                            .y = content.y - SELECTION_OVERHANG,
                            .w = to - from,
                            .h = content.h + (SELECTION_OVERHANG * 2.0F),
                        },
                        mano_color_scaled_alpha(mano_theme_selection, alpha));
}

static bool begin_pointer(mano_text_field_widget_t *widget, mano_widget_id_t id,
                          mano_widget_state_t *state, mano_rect_t content,
                          const char *shown, size_t shown_size,
                          const mano_text_style_t *style, bool password,
                          const char *text, size_t text_size, bool hot) {
    mano_frame_t *frame = widget->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);

    bool clicked = false;

    if (hot && buttons.pressed && mano_focus_state_pressed_id(focus) == 0U) {
        mano_widget_begin_pointer_edit(frame, id, state);
        clicked = true;

        const size_t landed =
            pointer_caret(widget, state, content, shown, shown_size, style,
                          password, text, text_size);

        state->caret = landed;
        state->anchor = landed;
    }

    // The latch waits for the pointer to move away from where it went down;
    // measuring against the content origin latched every press inside the box,
    // so a plain click became a selection drag.
    mano_widget_update_drag_latch(frame, id, state, true);

    if (state->dragging && buttons.down) {
        state->caret = pointer_caret(widget, state, content, shown, shown_size,
                                     style, password, text, text_size);
    }

    mano_widget_release_pointer_edit(frame, id, state);

    return clicked;
}

static void publish_text_focus(mano_text_field_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t box,
                               mano_rect_t caret_box) {
    mano_focus_state_set_text_focus(mano_frame_focus(widget->frame),
                                    (mano_text_focus_t){
                                        .id = id,
                                        .box = box,
                                        .cursor = caret_box.x - box.x,
                                        .caret = caret_box,
                                    });
}

void mano_text_field_widget_frame(mano_text_field_widget_t *widget,
                                  mano_rect_t box, mano_widget_state_t *state,
                                  bool focused, bool enabled, float alpha) {
    mano_frame_t *frame = widget->frame;

    mano_frame_approach(frame, &state->focus,
                        (mano_anim_glide_t){
                            .target = focused ? 1.0F : 0.0F,
                            .speed = MANO_HOVER_SPEED,
                        });

    // The field owns its own enable glide because no pressable() drives these
    // states: a disabled field must fade to its disabled border the way a
    // disabled button does, not snap to it the frame the flag flips.
    if (!state->enabled_known) {
        state->enabled = enabled ? 1.0F : 0.0F;
        state->enabled_known = true;
    }

    mano_frame_approach(frame, &state->enabled,
                        (mano_anim_glide_t){
                            .target = enabled ? 1.0F : 0.0F,
                            .speed = MANO_ENABLE_SPEED,
                        });

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    const mano_corners_t radius = mano_uniform_corners(MANO_THEME_INPUT_RADIUS);

    const float fade = mano_scalar_clamp_unit(alpha);

    mano_draw_list_fill_rounded(
        draw, box,
        mano_color_scaled_alpha(
            mano_color_mix(mano_theme_input, mano_theme_input_focus,
                           mano_scalar_clamp_unit(state->focus)),
            fade),
        radius);

    const mano_color_t stroke_color =
        mano_color_mix(mano_theme_border, mano_theme_border_focus,
                       mano_scalar_clamp_unit(state->focus));

    const float on = mano_scalar_clamp_unit(state->enabled);

    mano_draw_list_stroke(
        draw, box,
        mano_color_scaled_alpha(
            mano_color_mix(mano_theme_border_disabled, stroke_color, on), fade),
        radius, MANO_THEME_STROKE);
}

static void draw_field(mano_text_field_widget_t *widget, mano_widget_id_t id,
                       mano_rect_t box, mano_widget_state_t *state,
                       mano_rect_t content, const char *shown,
                       size_t shown_size, const mano_text_style_t *style,
                       bool password, const char *text, size_t text_size,
                       float caret_x, bool selecting, float blink, bool focused,
                       float alpha, mano_color_t tint) {
    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    mano_text_engine_t *engine = mano_surface_painter_text(widget->painter);

    mano_text_field_widget_frame(widget, box, state, focused, true, alpha);

    mano_draw_list_push_clip(draw, content);

    if (selecting) {
        paint_selection(widget, state, content, shown, shown_size, style,
                        password, text, text_size, alpha);
    }

    mano_text_style_t visible = *style;
    visible.tint = mano_color_scaled_alpha(tint, alpha);

    mano_text_engine_draw(engine, draw, shown, shown_size,
                          (mano_rect_t){
                              .x = content.x - state->scroll,
                              .y = content.y,
                              .w = content.w + state->scroll,
                              .h = content.h,
                          },
                          &visible);

    // A password must not reveal the input method's provisional text.
    size_t composition_size = 0U;

    const char *composition = mano_keyboard_input_composition(
        mano_frame_keys(widget->frame), &composition_size);

    if (composition_size > 0U && !password) {
        mano_text_engine_draw(engine, draw, composition, composition_size,
                              (mano_rect_t){
                                  .x = content.x + caret_x,
                                  .y = content.y,
                                  .w = content.w,
                                  .h = content.h,
                              },
                              &visible);
    }

    const mano_rect_t caret_box = {
        .x = content.x + caret_x,
        .y = content.y,
        .w = CARET_WIDTH,
        .h = content.h,
    };

    if (focused) {
        publish_text_focus(widget, id, box, caret_box);
    }

    mano_surface_painter_draw_caret(widget->painter, caret_box, blink, alpha);

    mano_draw_list_pop_clip(draw);
}

mano_text_field_widget_t *
mano_text_field_widget_create(mano_frame_t *frame,
                              mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_text_field_widget_t *widget = (mano_text_field_widget_t *)calloc(
        1U, sizeof(mano_text_field_widget_t));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    return widget;
}

void mano_text_field_widget_destroy(mano_text_field_widget_t *widget) {
    free(widget);
}

mano_text_input_result_t mano_text_field_widget_text_input(
    mano_text_field_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool password, float opacity,
    mano_text_charset_t charset) {
    return mano_text_field_widget_text_input_tinted(
        widget, id, box, text, max_length, password, opacity, charset,
        mano_theme_body_text);
}

mano_text_input_result_t mano_text_field_widget_text_input_tinted(
    mano_text_field_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool password, float opacity,
    mano_text_charset_t charset, mano_color_t tint) {
    mano_text_input_result_t result = {false, false, false};

    if (widget == NULL || text == NULL) {
        return result;
    }

    // An empty buffer is legal, but a text whose block is missing or overruns
    // its capacity cannot be edited in place without corrupting memory.
    if (text->data == NULL ? text->size != 0U : text->size >= text->capacity) {
        return result;
    }

    mano_frame_t *frame = widget->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);

    mano_widget_state_t *state = mano_frame_state(frame, id);

    mano_text_edit_buffer_clamp_text_offsets(text->data, text->size, state);

    const float alpha = mano_scalar_clamp_unit(opacity);

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const bool hot = mano_frame_hot(frame, box);

    const bool focused = mano_focus_state_focus_id(focus) == id &&
                         mano_focus_state_interactive(focus) &&
                         !mano_focus_state_blocked(focus);

    mano_text_edit_buffer_drop_idle_selection(state, focused);

    const mano_rect_t content = mano_text_content_box(box);

    if (password) {
        (void)refresh_password_mask(state, text->data, text->size);
    }

    // The painted run: the bullet mask for a password field, the text itself
    // otherwise. Both stay valid until the next edit.
    const char *shown = password ? state->mask : text->data;
    size_t shown_size = password ? state->mask_size : text->size;

    if (shown == NULL) {
        shown = "";
        shown_size = 0U;
    }

    const bool clicked =
        begin_pointer(widget, id, state, content, shown, shown_size, &style,
                      password, text->data, text->size, hot);

    size_t typed_size = 0U;
    (void)mano_keyboard_input_text_input(mano_frame_keys(frame), &typed_size);
    const bool typed = typed_size > 0U;

    edit_focused_field(widget, focused, text, state, max_length, charset,
                       &result);

    // An edit can reallocate the block, so the painted run is taken again
    // after the field consumed this frame's input.
    if (password) {
        (void)refresh_password_mask(state, text->data, text->size);
    }

    shown = password ? state->mask : text->data;
    shown_size = password ? state->mask_size : text->size;

    if (shown == NULL) {
        shown = "";
        shown_size = 0U;
    }

    const mano_caret_paint_t paint =
        mano_widget_caret_paint_of(frame, state, focused, clicked, typed);

    const float caret_x = mano_text_engine_caret_offset(
        mano_surface_painter_text(widget->painter), shown, shown_size, &style,
        shown_offset(password, text->data, text->size, state->caret));

    follow_caret(state, caret_x, content.w);

    draw_field(widget, id, box, state, content, shown, shown_size, &style,
               password, text->data, text->size, caret_x - state->scroll,
               paint.selecting, paint.blink, focused, alpha, tint);

    return result;
}

void mano_text_field_widget_publish_focus(mano_text_field_widget_t *widget,
                                          mano_widget_id_t id, mano_rect_t box,
                                          mano_rect_t caret_box) {
    if (widget == NULL) {
        return;
    }

    publish_text_focus(widget, id, box, caret_box);
}
