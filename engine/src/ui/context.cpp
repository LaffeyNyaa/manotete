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

/// How many pixels one logical window coordinate spans, which is one wherever
/// the window reports no logical size at all.
float coordinate_factor(int logical, int pixels) {
    if (logical <= 0) {
        return 1.0F;
    }

    return static_cast<float>(pixels) / static_cast<float>(logical);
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
              .frame = frame_state(),
              .white = gpu::texture_none,
              .scale = 1.0F,
              .delta_time = 0.0F,
              .dp_width = 0,
              .dp_height = 0,
              .full_dp_width = 0,
              .full_dp_height = 0,
              .inset = viewport_inset(),
              .pixel_width = 0,
              .pixel_height = 0,
              .inset_window = nullptr,
              .inset_pixel_width = 0,
              .inset_pixel_height = 0,
              .inset_dirty = true,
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

        full_dp_width =
            std::max(1, static_cast<int>(std::lround(
                            static_cast<float>(pixel_width) / scale)));

        full_dp_height =
            std::max(1, static_cast<int>(std::lround(
                            static_cast<float>(pixel_height) / scale)));

        SDL_Window *window = gpu->window();

        if (inset_dirty || window != inset_window ||
            pixel_width != inset_pixel_width ||
            pixel_height != inset_pixel_height) {
            inset_window = window;
            inset_pixel_width = pixel_width;
            inset_pixel_height = pixel_height;
            inset_dirty = false;
            inset = protected_inset();
        }

        dp_width = std::max(1, full_dp_width - inset.left - inset.right);
        dp_height = std::max(1, full_dp_height - inset.top - inset.bottom);

        text.set_scale(scale);
    }

    /// The pixels this frame keeps clear of the window's edges.
    [[nodiscard]] viewport_inset protected_inset() const {
        SDL_Window *window = gpu->window();

        if (window == nullptr) {
            return {};
        }

        int window_width = 0;
        int window_height = 0;

        SDL_GetWindowSizeInPixels(window, &window_width, &window_height);

        // A frame that is not the window belongs to no window: video export
        // renders the stage offscreen at its own resolution, where a notch and
        // a navigation bar mean nothing, so it keeps the whole surface.
        if (window_width != pixel_width || window_height != pixel_height) {
            return {};
        }

        SDL_Rect area{};

        if (!SDL_GetWindowSafeArea(window, &area)) {
            area = {};
        }

        int logical_width = 0;
        int logical_height = 0;

        SDL_GetWindowSize(window, &logical_width, &logical_height);

        // The protected rectangle arrives in the window's logical coordinates,
        // which the density between that space and the back buffer turns into
        // the pixels the layout is measured in.
        const auto x = coordinate_factor(logical_width, window_width);
        const auto y = coordinate_factor(logical_height, window_height);

        return target_viewport_inset(
            {
                .x = static_cast<float>(area.x) * x,
                .y = static_cast<float>(area.y) * y,
                .w = static_cast<float>(area.w) * x,
                .h = static_cast<float>(area.h) * y,
            },
            pixel_width, pixel_height, scale);
    }

    void update_pan();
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
        record_context_mouse(state, event);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        record_context_text(state, event);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        record_context_touch(state, event);
        break;
    case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        state.inset_dirty = true;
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
    touch_detail::begin_frame(state.touch, SDL_GetTicks(), gestures);
    gestures.zoom_anchor.y += state.pan;

    assemble_context_frame(state, gestures);

    state.draw.begin(state.white);

    state.draw.set_viewport(
        state.frame.viewport,
        {.width = state.pixel_width, .height = state.pixel_height});
}

void context::end_frame() {
    impl &state = *impl_;
    frame_state &frame = state.frame;

    frame.interactive = true;
    frame.blocked = false;

    // The screen reads these areas from the previous frame, because popups
    // paint after it; clearing here keeps a closed dropdown from blocking the
    // wheel and a blurred text area from holding it.
    frame.popup_wheel_area = {};

    frame.text_scroll_area = {};

    // Popups may queue further popups while they run; each sweep draws a layer
    // above the previous one instead of invalidating the list being iterated.
    while (!frame.popups.empty()) {
        state.popup_layer.swap(frame.popups);

        for (const auto &popup : state.popup_layer) {
            popup();
        }

        state.popup_layer.clear();
    }

    // Popups see this frame's release before the press is consumed, or a
    // control inside a popup could never complete its click.
    if (frame.mouse_released) {
        frame.pressed_id = 0;
    }

    if (frame.mouse_pressed && !frame.focus_clicked) {
        frame.focus_id = 0;
    }

    if (state.cover > 0.0F) {
        state.draw.fill(frame.viewport,
                        theme::backdrop.with_alpha(static_cast<std::uint8_t>(
                            std::clamp(state.cover, 0.0F, 1.0F) * 255.0F)));
    }

    // A readout only reports; taking pointer input here would let the frame
    // counter swallow the click that closes the menu underneath it.
    frame.interactive = false;

    state.readout_layer.swap(frame.readouts);

    for (const auto &readout : state.readout_layer) {
        readout();
    }

    state.readout_layer.clear();

    state.touch_capture = frame.touch_capture;

    state.focus_active = frame.text_focus_id != 0;
    state.focus_box = frame.text_focus_box;
    state.focus_caret = frame.text_focus_caret;

    sync_context_text_input(state);
}

void context::impl::update_pan() {
    const int keyboard_pixels = platform::on_screen_keyboard_height();

    float target = 0.0F;

    if (focus_active && keyboard_pixels > 0) {
        const float keyboard = static_cast<float>(keyboard_pixels) / scale;

        const float edge = static_cast<float>(inset.bottom) / scale;

        // The keyboard rises over the window, not over the safe area, so the
        // lift is measured to the window's own bottom edge, which lies below
        // the extent a screen lays out in.
        const float visible_bottom =
            static_cast<float>(dp_height) + edge - keyboard;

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

frame_state &context::frame() { return impl_->frame; }

void context::clear_widgets() {
    impl_->frame.widgets.clear();
    impl_->frame.pressed_id = 0;
    impl_->frame.focus_id = 0;
    impl_->frame.popups.clear();
    impl_->frame.scroll_depth = 0;

    // A screen switch drops the regions an old screen claimed too, or the new
    // screen's first frame would leave its wheel held by a dropdown or editor
    // that is already gone.
    impl_->frame.text_scroll_area = {};
    impl_->frame.popup_wheel_area = {};

    // A screen switch drops the widget the finger was captured by along with
    // the rest of the interaction state, or the new screen would find its page
    // refusing to scroll.
    impl_->touch_capture = 0;
    impl_->frame.touch_capture = 0;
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
    impl_->text.begin_prebake(i18n::codepoints());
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

    advance_splash_fade(state.splash_alpha, state.delta_time,
                        !done || shown_time < minimum_loading_time);

    draw_splash_screen(state.draw, state.text, state.frame.viewport,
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
} // namespace manotete::engine::ui
