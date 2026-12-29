#include "manotete/engine/ui/context.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/keyboard.h"
#include "manotete/engine/ui/context_state.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scale_policy.h"
#include "manotete/engine/ui/splash_screen.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/touch_input.h"

static const float MAXIMUM_FRAME_TIME = 0.1F;
static const float MINIMUM_LOADING_TIME = 0.35F;
static const float KEYBOARD_MARGIN = 12.0F;
static const float KEYBOARD_PAN_SPEED = 2600.0F;

struct mano_context {
    mano_context_state_t state;
};

static float clamp_delta(float delta_time) {
    if (!(delta_time > 0.0F)) {
        return 0.0F;
    }

    return fminf(delta_time, MAXIMUM_FRAME_TIME);
}

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

static int clamp_int(int value, int low, int high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

static mano_point_t touch_in_dp(const mano_context_state_t *state,
                                mano_point_t normalized) {
    normalized.x = normalized.x * (float)state->pixel_width / state->scale;
    normalized.y = normalized.y * (float)state->pixel_height / state->scale;
    return normalized;
}

static mano_point_t mouse_in_dp(const mano_context_state_t *state) {
    mano_point_t result = state->pending_mouse;

    result.x /= state->scale;
    result.y /= state->scale;
    return result;
}

static void resize(mano_context_state_t *state, mano_dp_extent_t logical,
                   mano_pixel_extent_t pixels) {
    state->pixel_width = pixels.width > 0 ? pixels.width : logical.width;
    state->pixel_height = pixels.height > 0 ? pixels.height : logical.height;

    state->scale =
        mano_target_ui_scale(state->pixel_width, state->pixel_height);

    if (state->scale <= 0.0F) {
        state->scale = 1.0F;
    }

    const int dp_width = (int)lroundf((float)state->pixel_width / state->scale);

    const int dp_height =
        (int)lroundf((float)state->pixel_height / state->scale);

    state->dp_width = dp_width > 1 ? dp_width : 1;
    state->dp_height = dp_height > 1 ? dp_height : 1;

    mano_text_engine_set_scale(state->text, state->scale);
}

static void update_pan(mano_context_state_t *state) {
    const int keyboard_pixels = mano_keyboard_on_screen_keyboard_height();

    float target = 0.0F;

    if (state->focus_active && keyboard_pixels > 0) {
        const float keyboard = (float)keyboard_pixels / state->scale;
        const float visible_bottom = (float)state->dp_height - keyboard;

        const mano_rect_t anchor = mano_rect_empty(state->focus_caret)
                                       ? state->focus_box
                                       : state->focus_caret;

        const float needed =
            mano_rect_bottom(anchor) + KEYBOARD_MARGIN - visible_bottom;

        target = needed > 0.0F ? needed : 0.0F;
    }

    const float step = state->delta_time * KEYBOARD_PAN_SPEED;

    if (state->pan < target) {
        const float next = state->pan + step;
        state->pan = next < target ? next : target;
    } else {
        const float next = state->pan - step;
        state->pan = next > target ? next : target;
    }
}

static void record_mouse(mano_context_state_t *state, const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
        state->pending_mouse = (mano_point_t){
            .x = event->motion.x,
            .y = event->motion.y,
        };

        state->pending_mouse_valid = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        state->pending_mouse = (mano_point_t){
            .x = event->button.x,
            .y = event->button.y,
        };

        state->pending_mouse_valid = true;

        if (event->button.button == SDL_BUTTON_LEFT) {
            state->pending_left_down = true;
            state->left_down = true;
        } else if (event->button.button == SDL_BUTTON_RIGHT) {
            state->pending_right_down = true;
        } else if (event->button.button == SDL_BUTTON_MIDDLE) {
            state->pending_middle_down = true;
            state->middle_down = true;
        }

        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        // A release carries the position it happened at, which can be newer
        // than the last motion event when the pointer is warped or synthesized.
        state->pending_mouse = (mano_point_t){
            .x = event->button.x,
            .y = event->button.y,
        };

        state->pending_mouse_valid = true;

        if (event->button.button == SDL_BUTTON_LEFT) {
            state->pending_left_up = true;
            state->left_down = false;
        } else if (event->button.button == SDL_BUTTON_MIDDLE) {
            state->middle_down = false;
        }

        break;
    case SDL_EVENT_MOUSE_WHEEL:
        state->pending_wheel += event->wheel.y;
        break;
    default:
        break;
    }
}

static void record_text(mano_context_state_t *state, const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN: {
        const size_t count = state->pending_keys.keys_count;
        size_t capacity = state->pending_keys.keys_capacity;

        if (count >= capacity) {
            const size_t grown = capacity == 0U ? 8U : capacity * 2U;

            mano_key_event_t *keys = realloc(state->pending_keys.keys,
                                             grown * sizeof(mano_key_event_t));

            if (keys == NULL) {
                break;
            }

            state->pending_keys.keys = keys;
            state->pending_keys.keys_capacity = grown;
            capacity = grown;
        }

        (void)capacity;

        state->pending_keys.keys[count] = (mano_key_event_t){
            .keycode = event->key.key,
            .modifiers = (uint16_t)event->key.mod,
            .repeat = event->key.repeat,
        };

        state->pending_keys.keys_count = count + 1U;
        break;
    }
    case SDL_EVENT_KEY_UP:
        break;

    case SDL_EVENT_TEXT_INPUT: {
        const char *text = event->text.text;
        const size_t size = strlen(text);
        const size_t used = state->pending_keys.text_input_size;
        const size_t needed = used + size + 1U;

        if (needed > state->pending_keys.text_input_capacity) {
            size_t grown = state->pending_keys.text_input_capacity == 0U
                               ? 16U
                               : state->pending_keys.text_input_capacity * 2U;

            while (grown < needed) {
                grown *= 2U;
            }

            char *block = realloc(state->pending_keys.text_input, grown);

            if (block == NULL) {
                break;
            }

            state->pending_keys.text_input = block;
            state->pending_keys.text_input_capacity = grown;
        }

        memcpy(state->pending_keys.text_input + used, text, size + 1U);
        state->pending_keys.text_input_size = used + size;
        break;
    }

    case SDL_EVENT_TEXT_EDITING: {
        const char *text = event->edit.text;
        const size_t size = strlen(text);
        const size_t needed = size + 1U;

        if (needed > state->pending_keys.composition_capacity) {
            char *block = realloc(state->pending_keys.composition, needed);

            if (block == NULL) {
                break;
            }

            state->pending_keys.composition = block;
            state->pending_keys.composition_capacity = needed;
        }

        memcpy(state->pending_keys.composition, text, size + 1U);
        state->pending_keys.composition_size = size;
        break;
    }
    default:
        break;
    }
}

static void record_touch(mano_context_state_t *state, const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_FINGER_DOWN: {
        const mano_point_t position =
            touch_in_dp(state, (mano_point_t){
                                   .x = event->tfinger.x,
                                   .y = event->tfinger.y,
                               });

        const bool first = mano_touch_state_count(state->touch) == 0U;

        mano_touch_state_down(state->touch, event->tfinger.fingerID, position,
                              (uint64_t)(event->tfinger.timestamp / 1000000U));

        state->pending_mouse = (mano_point_t){
            .x = event->tfinger.x * (float)state->pixel_width,
            .y = event->tfinger.y * (float)state->pixel_height,
        };

        state->pending_mouse_valid = true;

        if (first) {
            state->pending_left_down = true;
            state->pending_left_up = false;
            state->left_down = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_MOTION: {
        const mano_point_t position =
            touch_in_dp(state, (mano_point_t){
                                   .x = event->tfinger.x,
                                   .y = event->tfinger.y,
                               });

        mano_touch_state_move(state->touch, event->tfinger.fingerID, position);

        const mano_finger_t finger =
            mano_touch_state_finger_at(state->touch, 0U);

        if (mano_touch_state_count(state->touch) > 0U &&
            finger.id == event->tfinger.fingerID) {
            state->pending_mouse = (mano_point_t){
                .x = event->tfinger.x * (float)state->pixel_width,
                .y = event->tfinger.y * (float)state->pixel_height,
            };

            state->pending_mouse_valid = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_UP: {
        mano_touch_gesture_t gesture;

        memset(&gesture, 0, sizeof(gesture));
        mano_touch_state_up(state->touch, event->tfinger.fingerID);

        // The tap flag is only observable through the gesture the next frame
        // assembles; read it back before the release clears the pending click.
        mano_touch_state_begin_frame(state->touch, 0U, &gesture);
        state->pending_left_up = gesture.tap_pending;
        state->left_down = false;
        break;
    }
    case SDL_EVENT_FINGER_CANCELED:
        mano_touch_state_cancel(state->touch);
        state->pending_left_up = false;
        state->left_down = false;
        break;
    default:
        break;
    }
}

static void assemble_frame(mano_context_state_t *state,
                           mano_touch_gesture_t gestures) {
    if (state->pending_mouse_valid) {
        state->mouse_dp = mouse_in_dp(state);
        state->pending_mouse_valid = false;
    }

    mano_point_t mouse = state->mouse_dp;

    mouse.y += state->pan;

    // A claim only lives as long as the finger that made it, so a screen that
    // stopped drawing its draggable control cannot keep the page from
    // scrolling.
    if (mano_touch_state_count(state->touch) == 0U) {
        state->touch_capture = 0U;
    }

    const mano_frame_begin_t input = {
        .metrics =
            {
                .scale = state->scale,
                .dt = state->delta_time,
                .dp_width = state->dp_width,
                .dp_height = state->dp_height,
                .pixel_width = state->pixel_width,
                .pixel_height = state->pixel_height,
            },
        .pointer =
            {
                .mouse = mouse,
                .buttons =
                    {
                        .down = state->left_down && !gestures.suppress_click &&
                                !gestures.long_pressed,
                        .pressed = state->pending_left_down &&
                                   !gestures.suppress_click,
                        .released =
                            state->pending_left_up && !gestures.suppress_click,
                        .right_pressed =
                            state->pending_right_down || gestures.long_pressed,
                        .middle_pressed = state->pending_middle_down,
                        .middle_down = state->middle_down,
                    },
                .wheel = {.step = state->pending_wheel, .used = false},
                .touch = gestures,
            },
        .focus =
            {
                .interactive = true,
                .blocked = state->cover > 0.01F,
                .focus_clicked = false,
            },
        .touch_capture = state->touch_capture,
    };

    // Swapping keeps the buffer the previous frame filled, so a frame that
    // types or presses keys does not allocate a fresh one.
    mano_keyboard_values_t keys = state->pending_keys;

    memset(&state->pending_keys, 0, sizeof(state->pending_keys));

    mano_frame_t *frame = state->frame;

    mano_frame_start(frame, input);
    mano_keyboard_input_swap(mano_frame_keys(frame), &keys);

    mano_focus_state_t *focus = mano_frame_focus(frame);

    if (gestures.suppress_click || gestures.long_pressed) {
        mano_focus_state_set_pressed_id(focus, 0U);
    }

    state->pending_left_down = false;
    state->pending_left_up = false;
    state->pending_right_down = false;
    state->pending_middle_down = false;
    state->pending_wheel = 0.0F;
}

static void sync_text_input(mano_context_state_t *state) {
    SDL_Window *window = mano_renderer_window(state->gpu);

    if (window == NULL) {
        return;
    }

    const mano_focus_state_t *focus = mano_frame_focus_const(state->frame);

    if (mano_focus_state_text_focus_id(focus) == 0U) {
        if (state->text_active) {
            SDL_StopTextInput(window);
            state->text_active = false;
            memset(&state->text_area, 0, sizeof(state->text_area));
            state->text_cursor = -1;
        }

        return;
    }

    if (!state->text_active) {
        state->text_active =
            SDL_StartTextInput(window) && SDL_TextInputActive(window);
    }

    if (!state->text_active) {
        return;
    }

    const mano_rect_t box = mano_focus_state_text_focus_box(focus);

    const int box_width = (int)lroundf(box.w * state->scale);
    const int box_height = (int)lroundf(box.h * state->scale);
    const int area_left = (int)lroundf(box.x * state->scale);
    const int area_top = (int)lroundf((box.y - state->pan) * state->scale);

    // The pan can move the focused box above the window while the keyboard is
    // still animating in, so keep the rectangle the input method gets inside
    // the window.
    const SDL_Rect area = {
        .x = clamp_int(area_left, 0,
                       state->pixel_width - box_width > 0
                           ? state->pixel_width - box_width
                           : 0),
        .y = clamp_int(area_top, 0,
                       state->pixel_height - box_height > 0
                           ? state->pixel_height - box_height
                           : 0),
        .w = box_width,
        .h = box_height,
    };

    const int cursor =
        (int)lroundf(mano_focus_state_text_focus_cursor(focus) * state->scale);

    if (area.x == state->text_area.x && area.y == state->text_area.y &&
        area.w == state->text_area.w && area.h == state->text_area.h &&
        cursor == state->text_cursor) {
        return;
    }

    SDL_SetTextInputArea(window, &area, cursor);
    state->text_area = area;
    state->text_cursor = cursor;
}

mano_context_t *mano_context_create(mano_renderer_t *target) {
    if (target == NULL) {
        return NULL;
    }

    mano_context_t *context = calloc(1U, sizeof(mano_context_t));

    if (context == NULL) {
        return NULL;
    }

    mano_context_state_t *state = &context->state;

    state->gpu = target;
    state->scale = 1.0F;
    state->text_cursor = -1;

    state->text = mano_text_engine_create(target);
    state->draw = mano_draw_list_create();
    state->frame = mano_frame_create();
    state->touch = mano_touch_state_create();

    if (state->text == NULL || state->draw == NULL || state->frame == NULL ||
        state->touch == NULL) {
        mano_context_destroy(context);
        return NULL;
    }

    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

    mano_frame_attach(state->frame, (mano_render_targets_t){
                                        .gpu = state->gpu,
                                        .draw = state->draw,
                                        .text = state->text,
                                    });

    const uint8_t pixel[4] = {255U, 255U, 255U, 255U};

    state->white = mano_renderer_texture_create_rgba8(
        target, pixel, (mano_pixel_size_t){.width = 1, .height = 1});

    if (state->white == MANO_TEXTURE_NONE) {
        mano_context_destroy(context);
        return NULL;
    }

    state->last_tick = SDL_GetTicks();

    return context;
}

void mano_context_destroy(mano_context_t *context) {
    if (context == NULL) {
        return;
    }

    mano_context_state_t *state = &context->state;

    if (state->white != MANO_TEXTURE_NONE && state->gpu != NULL) {
        mano_renderer_texture_destroy(state->gpu, state->white);
    }

    mano_deferred_entries_release(&state->popup_layer);
    mano_deferred_entries_release(&state->readout_layer);
    mano_keyboard_values_release(&state->pending_keys);
    mano_touch_state_destroy(state->touch);
    mano_frame_destroy(state->frame);
    mano_draw_list_destroy(state->draw);
    mano_text_engine_destroy(state->text);
    free(context);
}

void mano_context_handle_event(mano_context_t *context,
                               const SDL_Event *event) {
    if (event == NULL) {
        return;
    }

    mano_context_state_t *state = &context->state;

    switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        record_mouse(state, event);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        record_text(state, event);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        record_touch(state, event);
        break;
    default:
        break;
    }
}

void mano_context_begin_frame(mano_context_t *context, mano_dp_extent_t logical,
                              mano_pixel_extent_t pixels, float delta_time) {
    mano_context_state_t *state = &context->state;

    state->delta_time = clamp_delta(delta_time);
    resize(state, logical, pixels);
    mano_text_engine_begin_frame(state->text);
    update_pan(state);

    mano_touch_gesture_t gestures;

    memset(&gestures, 0, sizeof(gestures));
    mano_touch_state_begin_frame(state->touch, SDL_GetTicks(), &gestures);
    gestures.zoom_anchor.y += state->pan;

    assemble_frame(state, gestures);

    mano_draw_list_begin(state->draw, state->white);

    mano_draw_list_set_viewport(
        state->draw,
        mano_frame_metrics_viewport(mano_frame_metrics_of(state->frame)),
        (mano_pixel_extent_t){
            .width = state->pixel_width,
            .height = state->pixel_height,
        });
}

void mano_context_end_frame(mano_context_t *context) {
    mano_context_state_t *state = &context->state;
    mano_frame_t *frame = state->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);
    mano_deferred_layers_t *deferred = mano_frame_deferred(frame);

    mano_focus_state_set_interactive(focus, true);
    mano_focus_state_set_blocked(focus, false);

    // The screen reads these areas from the previous frame, because popups
    // paint after it; clearing here keeps a closed dropdown from blocking the
    // wheel and a blurred text area from holding it.
    mano_pointer_input_clear_areas(pointer);

    // Popups may queue further popups while they run; each sweep draws a layer
    // above the previous one instead of invalidating the list being iterated.
    while (mano_deferred_layers_has_popups(deferred)) {
        mano_deferred_layers_take_popups(deferred, &state->popup_layer);

        for (size_t index = 0U; index < state->popup_layer.count; index++) {
            const mano_deferred_entry_t *entry =
                &state->popup_layer.items[index];

            if (entry->callback != NULL) {
                entry->callback(entry->userdata);
            }
        }

        state->popup_layer.count = 0U;
    }

    // Popups see this frame's release before the press is consumed, or a
    // control inside a popup could never complete its click.
    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer_const(frame));

    mano_focus_state_sweep_end(focus, buttons.released, buttons.pressed);

    if (state->cover > 0.0F) {
        mano_draw_list_fill(
            state->draw,
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
            mano_color_with_alpha(
                mano_theme_backdrop,
                (uint8_t)(clamp_unit(state->cover) * 255.0F)));
    }

    // A readout only reports; taking pointer input here would let the frame
    // counter swallow the click that closes the menu underneath it.
    mano_focus_state_set_interactive(focus, false);

    mano_deferred_layers_take_readouts(deferred, &state->readout_layer);

    for (size_t index = 0U; index < state->readout_layer.count; index++) {
        const mano_deferred_entry_t *entry = &state->readout_layer.items[index];

        if (entry->callback != NULL) {
            entry->callback(entry->userdata);
        }
    }

    state->readout_layer.count = 0U;

    const mano_focus_state_t *read_focus = mano_frame_focus_const(frame);

    state->touch_capture = mano_focus_state_touch_capture(read_focus);
    state->focus_active = mano_focus_state_text_focus_id(read_focus) != 0U;
    state->focus_box = mano_focus_state_text_focus_box(read_focus);
    state->focus_caret = mano_focus_state_text_focus_caret(read_focus);

    sync_text_input(state);
}

void mano_context_render(mano_context_t *context) {
    mano_context_state_t *state = &context->state;

    if (mano_draw_list_empty(state->draw)) {
        return;
    }

    mano_draw_list_set_vertical_pan(state->draw, state->pan);

    mano_renderer_draw_ui_prepare(state->gpu, (mano_pixel_size_t){
                                                  .width = state->pixel_width,
                                                  .height = state->pixel_height,
                                              });

    mano_draw_list_submit(state->draw, state->gpu, state->scale);
}

mano_frame_t *mano_context_frame(mano_context_t *context) {
    return context->state.frame;
}

void mano_context_clear_widgets(mano_context_t *context) {
    mano_frame_clear_widgets(context->state.frame);
    context->state.touch_capture = 0U;
}

float mano_context_scale(const mano_context_t *context) {
    return context->state.scale;
}

int mano_context_width(const mano_context_t *context) {
    return context->state.dp_width;
}

int mano_context_height(const mano_context_t *context) {
    return context->state.dp_height;
}

void mano_context_reset_text_cache(mano_context_t *context) {
    mano_text_engine_clear(context->state.text);
}

void mano_context_set_cover(mano_context_t *context, float alpha) {
    context->state.cover = alpha;
}

float mano_context_cover(const mano_context_t *context) {
    return context->state.cover;
}

void mano_context_begin_splash_text(mano_context_t *context) {
    const mano_codepoints_result_t result = mano_splash_codepoints();

    if (result.status == MANO_OK) {
        mano_text_engine_prebake_now(context->state.text, result.points,
                                     result.count);
    }

    free(result.points);
}

void mano_context_begin_font_prebake(mano_context_t *context) {
    const mano_codepoints_result_t result =
        mano_locale_codepoints(mano_locale_instance());

    if (result.status == MANO_OK) {
        mano_text_engine_begin_prebake(context->state.text, result.points,
                                       result.count);
    }

    free(result.points);
}

void mano_context_advance_font_prebake(mano_context_t *context,
                                       uint64_t budget_microseconds) {
    mano_text_engine_advance_prebake(context->state.text, budget_microseconds);
}

float mano_context_font_prebake_progress(const mano_context_t *context) {
    return mano_text_engine_prebake_progress(context->state.text);
}

bool mano_context_font_prebake_pending(const mano_context_t *context) {
    return mano_text_engine_prebake_pending(context->state.text);
}

bool mano_context_font_prebake_cached(const mano_context_t *context) {
    return mano_text_engine_prebake_cached(context->state.text);
}

bool mano_context_splash_frame(mano_context_t *context,
                               mano_dp_extent_t logical,
                               mano_pixel_extent_t pixels,
                               mano_splash_phase_t phase, float progress,
                               bool done) {
    mano_context_state_t *state = &context->state;
    const uint64_t now = SDL_GetTicks();

    const float delta_time = (float)(now - state->last_tick) / 1000.0F;

    state->last_tick = now;

    if (state->loading_started == 0U) {
        state->loading_started = now;
    }

    mano_context_begin_frame(context, logical, pixels, delta_time);

    const float shown_time = (float)(now - state->loading_started) / 1000.0F;

    mano_splash_advance_fade(&state->splash_alpha, state->delta_time,
                             !done || shown_time < MINIMUM_LOADING_TIME);

    mano_splash_draw(
        state->draw, state->text,
        mano_frame_metrics_viewport(mano_frame_metrics_of(state->frame)),
        state->splash_alpha, phase, progress);

    mano_context_end_frame(context);
    mano_context_render(context);
    mano_renderer_present(state->gpu);

    return state->splash_alpha > 0.0F;
}

bool mano_context_splash_frame_loose(mano_context_t *context, int width,
                                     int height, int pixel_width,
                                     int pixel_height,
                                     mano_splash_phase_t phase, float progress,
                                     bool done) {
    return mano_context_splash_frame(
        context, (mano_dp_extent_t){.width = width, .height = height},
        (mano_pixel_extent_t){.width = pixel_width, .height = pixel_height},
        phase, progress, done);
}

void mano_context_finish_splash(mano_context_t *context) {
    context->state.splash_alpha = 0.0F;
    context->state.cover = 1.0F;
}
