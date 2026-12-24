#include "manotete/engine/ui/context.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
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
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/touch_input.h"

namespace manotete::engine::ui {
namespace {
constexpr float maximum_frame_time = 0.1F;
constexpr float minimum_loading_time = 0.35F;
constexpr float keyboard_margin = 12.0F;
constexpr float keyboard_pan_speed = 2600.0F;

float clamp_delta(float delta_time) {
    if (!(delta_time > 0.0F)) {
        return 0.0F;
    }

    return std::min(delta_time, maximum_frame_time);
}

point touch_in_dp(const context_state &state, point normalized) {
    normalized.x =
        normalized.x * static_cast<float>(state.pixel_width) / state.scale;

    normalized.y =
        normalized.y * static_cast<float>(state.pixel_height) / state.scale;

    return normalized;
}

point mouse_in_dp(const context_state &state) {
    point result = state.pending_mouse;

    result.x /= state.scale;
    result.y /= state.scale;
    return result;
}
} // namespace

/// The per-frame bookkeeping a context adds on top of the state its input
/// helpers share: it owns the white texture and the window-derived layout.
struct context::impl : context_state {
    explicit impl(gpu::renderer &target)
        : context_state{
              .gpu = &target,
              .text = text_engine(target),
              .draw = {},
              .frame = {},
              .white = gpu::texture_none,
              .scale = 1.0F,
              .delta_time = 0.0F,
              .dp_width = 0,
              .dp_height = 0,
              .pixel_width = 0,
              .pixel_height = 0,
              .pending_mouse = point(),
              .pending_mouse_valid = false,
              .pending_left_down = false,
              .pending_left_up = false,
              .pending_right_down = false,
              .pending_middle_down = false,
              .pending_wheel = 0.0F,
              .left_down = false,
              .middle_down = false,
              .pending_keys = {},
              .pending_text = {},
              .pending_composition = {},
              .touch = touch_detail::state(),
              .popup_layer = {},
              .readout_layer = {},
              .cover = 0.0F,
              .splash_alpha = 0.0F,
              .last_tick = 0,
              .loading_started = 0,
              .text_area = {},
              .text_cursor = -1,
              .text_active = false,
              .mouse_dp = point(),
              .focus_box = rect(),
              .focus_caret = rect(),
              .focus_active = false,
              .pan = 0.0F,
              .touch_capture = 0,
          } {
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

        frame.attach({.gpu = gpu, .draw = &draw, .text = &text});

        const std::array<std::uint8_t, 4> pixel = {255, 255, 255, 255};

        white =
            gpu->texture_create_rgba8(pixel.data(), {.width = 1, .height = 1});

        if (white == gpu::texture_none) {
            throw std::runtime_error("failed to create the white texture");
        }

        last_tick = SDL_GetTicks();
    }

    ~impl() { gpu->texture_destroy(white); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void resize(const dp_extent &logical, const pixel_extent &pixels) {
        pixel_width = pixels.width > 0 ? pixels.width : logical.width;
        pixel_height = pixels.height > 0 ? pixels.height : logical.height;

        scale = target_ui_scale(pixel_width, pixel_height);

        if (scale <= 0.0F) {
            scale = 1.0F;
        }

        dp_width = std::max(1, static_cast<int>(std::lround(
                                   static_cast<float>(pixel_width) / scale)));

        dp_height = std::max(1, static_cast<int>(std::lround(
                                    static_cast<float>(pixel_height) / scale)));

        text.set_scale(scale);
    }

    void update_pan();

    void record_mouse(const SDL_Event &event);
    void record_text(const SDL_Event &event);
    void record_touch(const SDL_Event &event);
    void assemble_frame(touch_gesture &gestures);
    void sync_text_input();
};

context::context(gpu::renderer &target)
    : impl_(std::make_unique<impl>(target)) {}

context::~context() = default;

void context::handle_event(const SDL_Event &event) {
    impl &state = *impl_;

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        state.record_mouse(event);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        state.record_text(event);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        state.record_touch(event);
        break;
    default:
        break;
    }
}

void context::begin_frame(const dp_extent &logical, const pixel_extent &pixels,
                          float delta_time) {
    impl &state = *impl_;
    state.delta_time = clamp_delta(delta_time);
    state.resize(logical, pixels);
    state.text.begin_frame();
    state.update_pan();

    touch_gesture gestures;
    state.touch.begin_frame(SDL_GetTicks(), gestures);
    gestures.zoom_anchor.y += state.pan;

    state.assemble_frame(gestures);

    state.draw.begin(state.white);

    state.draw.set_viewport(
        state.frame.metrics().viewport(),
        {.width = state.pixel_width, .height = state.pixel_height});
}

void context::end_frame() {
    impl &state = *impl_;
    class frame &frame = state.frame;

    frame.focus().set_interactive(true);
    frame.focus().set_blocked(false);

    // The screen reads these areas from the previous frame, because popups
    // paint after it; clearing here keeps a closed dropdown from blocking the
    // wheel and a blurred text area from holding it.
    frame.pointer().clear_areas();

    // Popups may queue further popups while they run; each sweep draws a layer
    // above the previous one instead of invalidating the list being iterated.
    while (frame.deferred().has_popups()) {
        state.popup_layer = frame.deferred().take_popups();

        for (const auto &popup : state.popup_layer) {
            popup();
        }

        state.popup_layer.clear();
    }

    // Popups see this frame's release before the press is consumed, or a
    // control inside a popup could never complete its click.
    const auto buttons = frame.pointer().buttons();
    frame.focus().sweep_end(buttons.released, buttons.pressed);

    if (state.cover > 0.0F) {
        state.draw.fill(frame.metrics().viewport(),
                        theme::backdrop.with_alpha(static_cast<std::uint8_t>(
                            std::clamp(state.cover, 0.0F, 1.0F) * 255.0F)));
    }

    // A readout only reports; taking pointer input here would let the frame
    // counter swallow the click that closes the menu underneath it.
    frame.focus().set_interactive(false);

    state.readout_layer = frame.deferred().take_readouts();

    for (const auto &readout : state.readout_layer) {
        readout();
    }

    state.readout_layer.clear();

    state.touch_capture = frame.focus().touch_capture();

    state.focus_active = frame.focus().text_focus_id() != 0;
    state.focus_box = frame.focus().text_focus_box();
    state.focus_caret = frame.focus().text_focus_caret();

    state.sync_text_input();
}

void context::impl::update_pan() {
    const int keyboard_pixels = platform::on_screen_keyboard_height();

    float target = 0.0F;

    if (focus_active && keyboard_pixels > 0) {
        const float keyboard = static_cast<float>(keyboard_pixels) / scale;
        const float visible_bottom = static_cast<float>(dp_height) - keyboard;

        const rect &anchor = focus_caret.empty() ? focus_box : focus_caret;

        target =
            std::max(0.0F, anchor.bottom() + keyboard_margin - visible_bottom);
    }

    const float step = delta_time * keyboard_pan_speed;

    if (pan < target) {
        pan = std::min(target, pan + step);
    } else {
        pan = std::max(target, pan - step);
    }
}

void context::render() {
    impl &state = *impl_;

    if (state.draw.empty()) {
        return;
    }

    state.draw.set_vertical_pan(state.pan);

    state.gpu->draw_ui_prepare(
        {.width = state.pixel_width, .height = state.pixel_height});

    state.draw.submit(*state.gpu, state.scale);
}

frame &context::frame() { return impl_->frame; }

void context::clear_widgets() {
    impl_->frame.clear_widgets();
    impl_->touch_capture = 0;
}

float context::scale() const { return impl_->scale; }

int context::width() const { return impl_->dp_width; }

int context::height() const { return impl_->dp_height; }

void context::reset_text_cache() { impl_->text.clear(); }

void context::set_cover(float alpha) { impl_->cover = alpha; }

float context::cover() const { return impl_->cover; }

void context::begin_splash_text() {
    impl_->text.prebake_now(splash_codepoints());
}

void context::begin_font_prebake() {
    impl_->text.begin_prebake(i18n::locale::codepoints());
}

void context::advance_font_prebake(std::uint64_t budget_microseconds) {
    impl_->text.advance_prebake(budget_microseconds);
}

float context::font_prebake_progress() const {
    return impl_->text.prebake_progress();
}

bool context::font_prebake_pending() const {
    return impl_->text.prebake_pending();
}

bool context::font_prebake_cached() const {
    return impl_->text.prebake_cached();
}

bool context::splash_frame(const dp_extent &logical, const pixel_extent &pixels,
                           splash_phase phase, float progress, bool done) {
    impl &state = *impl_;
    const std::uint64_t now = SDL_GetTicks();

    const float delta_time =
        static_cast<float>(now - state.last_tick) / 1000.0F;

    state.last_tick = now;

    if (state.loading_started == 0) {
        state.loading_started = now;
    }

    begin_frame(logical, pixels, delta_time);

    const float shown_time =
        static_cast<float>(now - state.loading_started) / 1000.0F;

    splash_screen::advance_splash_fade(state.splash_alpha, state.delta_time,
                                       !done ||
                                           shown_time < minimum_loading_time);

    splash_screen::draw_splash_screen(state.draw, state.text,
                                      state.frame.metrics().viewport(),
                                      state.splash_alpha, phase, progress);

    end_frame();
    render();
    state.gpu->present();

    return state.splash_alpha > 0.0F;
}

bool context::splash_frame(int width, int height, int pixel_width,
                           int pixel_height, splash_phase phase, float progress,
                           bool done) {
    return splash_frame({.width = width, .height = height},
                        {.width = pixel_width, .height = pixel_height}, phase,
                        progress, done);
}

void context::finish_splash() {
    impl_->splash_alpha = 0.0F;
    impl_->cover = 1.0F;
}

void context::impl::record_mouse(const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        pending_mouse = {.x = event.motion.x, .y = event.motion.y};
        pending_mouse_valid = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        pending_mouse = {.x = event.button.x, .y = event.button.y};
        pending_mouse_valid = true;

        if (event.button.button == SDL_BUTTON_LEFT) {
            pending_left_down = true;
            left_down = true;
        } else if (event.button.button == SDL_BUTTON_RIGHT) {
            pending_right_down = true;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            pending_middle_down = true;
            middle_down = true;
        }

        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        // A release carries the position it happened at, which can be newer
        // than the last motion event when the pointer is warped or synthesized.
        pending_mouse = {.x = event.button.x, .y = event.button.y};
        pending_mouse_valid = true;

        if (event.button.button == SDL_BUTTON_LEFT) {
            pending_left_up = true;
            left_down = false;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            middle_down = false;
        }

        break;
    case SDL_EVENT_MOUSE_WHEEL:
        pending_wheel += event.wheel.y;
        break;
    default:
        break;
    }
}

void context::impl::record_text(const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN: {
        const auto modifiers = static_cast<std::uint16_t>(event.key.mod);

        pending_keys.push_back({
            .keycode = event.key.key,
            .modifiers = modifiers,
            .repeat = event.key.repeat,
        });

        break;
    }
    case SDL_EVENT_KEY_UP:
        break;
    case SDL_EVENT_TEXT_INPUT:
        pending_text += event.text.text;
        break;
    case SDL_EVENT_TEXT_EDITING:
        pending_composition = event.edit.text;
        break;
    default:
        break;
    }
}

void context::impl::record_touch(const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: {
        const point position =
            touch_in_dp(*this, {.x = event.tfinger.x, .y = event.tfinger.y});

        const bool first = touch.count == 0;

        touch.down(
            event.tfinger.fingerID, position,
            static_cast<std::uint64_t>(event.tfinger.timestamp / 1000000U));

        pending_mouse = {
            .x = event.tfinger.x * static_cast<float>(pixel_width),
            .y = event.tfinger.y * static_cast<float>(pixel_height),
        };

        pending_mouse_valid = true;

        if (first) {
            pending_left_down = true;
            pending_left_up = false;
            left_down = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_MOTION: {
        const point position =
            touch_in_dp(*this, {.x = event.tfinger.x, .y = event.tfinger.y});

        touch.move(event.tfinger.fingerID, position);

        if (touch.count > 0 &&
            touch.fingers.at(0).id == event.tfinger.fingerID) {
            pending_mouse = {
                .x = event.tfinger.x * static_cast<float>(pixel_width),
                .y = event.tfinger.y * static_cast<float>(pixel_height),
            };

            pending_mouse_valid = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_UP:
        touch.up(event.tfinger.fingerID);
        pending_left_up = touch.tap_pending;
        left_down = false;
        break;
    case SDL_EVENT_FINGER_CANCELED:
        touch.cancel();
        pending_left_up = false;
        left_down = false;
        break;
    default:
        break;
    }
}

void context::impl::assemble_frame(touch_gesture &gestures) {
    if (pending_mouse_valid) {
        mouse_dp = mouse_in_dp(*this);
        pending_mouse_valid = false;
    }

    point mouse = mouse_dp;
    mouse.y += pan;

    // A claim only lives as long as the finger that made it, so a screen that
    // stopped drawing its draggable control cannot keep the page from
    // scrolling.
    if (touch.count == 0) {
        touch_capture = 0;
    }

    const frame_begin input{
        .metrics =
            {
                .scale = scale,
                .dt = delta_time,
                .dp_width = dp_width,
                .dp_height = dp_height,
                .pixel_width = pixel_width,
                .pixel_height = pixel_height,
            },
        .pointer =
            {
                .mouse = mouse,
                .buttons =
                    {
                        .down = left_down && !gestures.suppress_click &&
                                !gestures.long_pressed,
                        .pressed =
                            pending_left_down && !gestures.suppress_click,
                        .released = pending_left_up && !gestures.suppress_click,
                        .right_pressed =
                            pending_right_down || gestures.long_pressed,
                        .middle_pressed = pending_middle_down,
                        .middle_down = middle_down,
                    },
                .wheel = {.step = pending_wheel, .used = false},
                .touch = gestures,
            },
        .focus =
            {
                .interactive = true,
                .blocked = cover > 0.01F,
            },
        .touch_capture = touch_capture,
    };

    touch.tap_pending = false;

    // Swapping keeps the buffer the previous frame filled, so a frame that
    // types or presses keys does not allocate a fresh one.
    keyboard_values keys;
    keys.keys.swap(pending_keys);
    keys.text_input.swap(pending_text);
    keys.composition.swap(pending_composition);

    pending_keys.clear();
    pending_text.clear();
    pending_composition.clear();

    frame.begin(input);
    frame.keys().swap(keys);

    if (gestures.suppress_click || gestures.long_pressed) {
        frame.focus().set_pressed_id(0);
    }

    pending_left_down = false;
    pending_left_up = false;
    pending_right_down = false;
    pending_middle_down = false;
    pending_wheel = 0.0F;
}

void context::impl::sync_text_input() {
    SDL_Window *window = gpu->window();

    if (window == nullptr) {
        return;
    }

    if (frame.focus().text_focus_id() == 0) {
        if (text_active) {
            SDL_StopTextInput(window);
            text_active = false;
            text_area = {};
            text_cursor = -1;
        }

        return;
    }

    if (!text_active) {
        text_active = SDL_StartTextInput(window) && SDL_TextInputActive(window);
    }

    if (!text_active) {
        return;
    }

    const rect box = frame.focus().text_focus_box();

    const int box_width = static_cast<int>(std::lround(box.w * scale));

    const int box_height = static_cast<int>(std::lround(box.h * scale));

    const int area_left = static_cast<int>(std::lround(box.x * scale));

    const int area_top = static_cast<int>(std::lround((box.y - pan) * scale));

    // The pan can move the focused box above the window while the keyboard is
    // still animating in, so keep the rectangle the input method gets inside
    // the window.
    const SDL_Rect area{
        .x = std::clamp(area_left, 0, std::max(0, pixel_width - box_width)),
        .y = std::clamp(area_top, 0, std::max(0, pixel_height - box_height)),
        .w = box_width,
        .h = box_height,
    };

    const int cursor = static_cast<int>(
        std::lround(frame.focus().text_focus_cursor() * scale));

    if (area.x == text_area.x && area.y == text_area.y &&
        area.w == text_area.w && area.h == text_area.h &&
        cursor == text_cursor) {
        return;
    }

    SDL_SetTextInputArea(window, &area, cursor);
    text_area = area;
    text_cursor = cursor;
}
} // namespace manotete::engine::ui
