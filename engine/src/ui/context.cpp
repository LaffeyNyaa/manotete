#include "manotete/engine/ui/context.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/keyboard.h"
#include "manotete/engine/ui/scale_policy.h"
#include "manotete/engine/ui/splash_screen.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/touch_input.h"

namespace manotete::engine::ui {
namespace {
constexpr gpu::texture_id texture_none = gpu::texture_none;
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

struct context::impl {
    gpu::renderer *gpu = nullptr;
    text_engine text;
    draw_list draw;
    frame_state frame;
    gpu::texture_id white = texture_none;

    float scale = 1.0F;
    float delta_time = 0.0F;
    int dp_width = 0;
    int dp_height = 0;

    /// The window's own extent in dp, which the frame's viewport reports, while
    /// `dp_width` and `dp_height` give the smaller area the system never covers
    /// and that every screen lays itself out in.
    int full_dp_width = 0;

    int full_dp_height = 0;

    viewport_inset inset;
    int pixel_width = 0;
    int pixel_height = 0;

    /// The window the cached `inset` was measured for. The three window queries
    /// behind `protected_inset` run only when the window or its pixel size
    /// moved, or when the safe-area event marks the cache stale.
    SDL_Window *inset_window = nullptr;

    int inset_pixel_width = 0;
    int inset_pixel_height = 0;
    bool inset_dirty = true;

    point pending_mouse;
    bool pending_mouse_valid = false;
    bool pending_left_down = false;
    bool pending_left_up = false;
    bool pending_right_down = false;
    bool pending_middle_down = false;
    float pending_wheel = 0.0F;
    bool left_down = false;
    bool middle_down = false;
    std::vector<key_event> pending_keys;
    std::string pending_text;
    std::string pending_composition;
    touch_detail::state touch;

    /// Owns the buffers of the per-frame layers, so queueing a popup or a
    /// readout does not allocate again once the first frame has run.
    std::vector<std::function<void()>> popup_layer;

    std::vector<std::function<void()>> readout_layer;

    float cover = 0.0F;
    float splash_alpha = 0.0F;
    std::uint64_t last_tick = 0;
    std::uint64_t loading_started = 0;
    SDL_Rect text_area{};
    int text_cursor = -1;
    bool text_active = false;

    point mouse_dp;
    rect focus_box{};
    rect focus_caret{};
    bool focus_active = false;
    float pan = 0.0F;

    /// The widget that holds the finger, carried from the previous frame so a
    /// surface drawn before the holder still refuses the pan it lost.
    widget_id touch_capture = 0;

    explicit impl(gpu::renderer &target) : gpu(&target), text(target) {
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

        const std::array<std::uint8_t, 4> pixel = {255, 255, 255, 255};

        white =
            gpu->texture_create_rgba8(pixel.data(), {.width = 1, .height = 1});

        if (white == texture_none) {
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

    /// Where the window's top-left sits in the layout space, which is the
    /// origin the recorder shifts every recorded vertex by.
    [[nodiscard]] point viewport_origin_dp() const {
        return {
            .x = -static_cast<float>(inset.left) / scale,
            .y = -static_cast<float>(inset.top) / scale,
        };
    }

    [[nodiscard]] point mouse_in_dp() const {
        point result = pending_mouse;

        result.x = (result.x - static_cast<float>(inset.left)) / scale;
        result.y = (result.y - static_cast<float>(inset.top)) / scale;
        return result;
    }

    [[nodiscard]] point touch_in_dp(point normalized) const {
        normalized.x *= static_cast<float>(pixel_width);
        normalized.y *= static_cast<float>(pixel_height);
        normalized.x = (normalized.x - static_cast<float>(inset.left)) / scale;
        normalized.y = (normalized.y - static_cast<float>(inset.top)) / scale;
        return normalized;
    }

    void sync_text_input();

    void update_pan();

    /// Records the pointer position and the button flags one mouse event leaves
    /// behind.
    void record_mouse(const SDL_Event &event);

    /// Records the queued keystrokes, the committed text and the composition
    /// still in flight for an editor.
    void record_text(const SDL_Event &event);

    /// Folds one finger into the touch model and mirrors the primary finger as
    /// pointer state, so a single finger drives exactly one surface.
    void record_touch(const SDL_Event &event);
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
    case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        state.inset_dirty = true;
        break;
    default:
        break;
    }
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
            touch_in_dp({.x = event.tfinger.x, .y = event.tfinger.y});

        const bool first = touch.count == 0;

        touch_detail::down(
            touch, event.tfinger.fingerID, position,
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
            touch_in_dp({.x = event.tfinger.x, .y = event.tfinger.y});

        touch_detail::move(touch, event.tfinger.fingerID, position);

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

    case SDL_EVENT_FINGER_UP: {
        touch_detail::up(touch, event.tfinger.fingerID);
        pending_left_up = touch.tap_pending;
        left_down = false;
        break;
    }
    case SDL_EVENT_FINGER_CANCELED:
        touch_detail::cancel(touch);
        pending_left_up = false;
        left_down = false;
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

    frame_state &frame = state.frame;

    frame.gpu = state.gpu;
    frame.draw = &state.draw;
    frame.text = &state.text;
    frame.scale = state.scale;
    frame.dp_width = state.dp_width;
    frame.dp_height = state.dp_height;
    frame.pixel_width = state.pixel_width;
    frame.pixel_height = state.pixel_height;

    // The viewport is the window rather than the safe area, so a screen that
    // fills it still paints behind the protected edges while its own layout
    // origin stays inside them; the recorder shifts every vertex by the same
    // top-left.
    const point window_origin = state.viewport_origin_dp();

    frame.viewport = {
        .x = window_origin.x,
        .y = window_origin.y,
        .w = static_cast<float>(state.full_dp_width),
        .h = static_cast<float>(state.full_dp_height),
    };

    frame.dt = state.delta_time;

    if (state.pending_mouse_valid) {
        state.mouse_dp = state.mouse_in_dp();
        state.pending_mouse_valid = false;
    }

    frame.mouse = state.mouse_dp;
    frame.mouse.y += state.pan;

    frame.mouse_down =
        state.left_down && !gestures.suppress_click && !gestures.long_pressed;

    frame.mouse_pressed = state.pending_left_down && !gestures.suppress_click;
    frame.mouse_released = state.pending_left_up && !gestures.suppress_click;
    frame.right_pressed = state.pending_right_down || gestures.long_pressed;
    frame.middle_pressed = state.pending_middle_down;
    frame.middle_down = state.middle_down;
    frame.wheel = state.pending_wheel;
    frame.wheel_used = false;
    frame.touch = gestures;
    state.touch.tap_pending = false;

    // Swapping keeps the buffer the previous frame filled, so a frame that
    // types or presses keys does not allocate a fresh one.
    frame.keys.swap(state.pending_keys);
    frame.text_input.swap(state.pending_text);
    frame.composition.swap(state.pending_composition);

    state.pending_keys.clear();
    state.pending_text.clear();
    state.pending_composition.clear();

    frame.interactive = true;
    frame.blocked = state.cover > 0.01F;
    frame.popups.clear();
    frame.scroll_depth = 0;
    frame.focus_clicked = false;
    frame.text_focus_id = 0;
    frame.text_focus_box = {};
    frame.text_focus_cursor = 0.0F;
    frame.text_focus_caret = {};

    // A claim only lives as long as the finger that made it, so a screen that
    // stopped drawing its draggable control cannot keep the page from
    // scrolling.
    if (state.touch.count == 0) {
        state.touch_capture = 0;
    }

    frame.touch_capture = state.touch_capture;

    if (gestures.suppress_click || gestures.long_pressed) {
        frame.pressed_id = 0;
    }

    state.pending_left_down = false;
    state.pending_left_up = false;
    state.pending_right_down = false;
    state.pending_middle_down = false;
    state.pending_wheel = 0.0F;

    state.draw.begin(state.white);

    state.draw.set_viewport(frame.viewport, {
                                                .width = state.pixel_width,
                                                .height = state.pixel_height,
                                            });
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

    state.sync_text_input();
}

void context::impl::sync_text_input() {
    SDL_Window *window = gpu->window();

    if (window == nullptr) {
        return;
    }

    if (frame.text_focus_id == 0) {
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

    const int box_width =
        static_cast<int>(std::lround(frame.text_focus_box.w * scale));

    const int box_height =
        static_cast<int>(std::lround(frame.text_focus_box.h * scale));

    // The protected edges shift the layout origin, so the rectangle the input
    // method anchors its candidates on is measured from the window's corner.
    const int area_left =
        static_cast<int>(std::lround(frame.text_focus_box.x * scale)) +
        inset.left;

    const int area_top =
        static_cast<int>(std::lround((frame.text_focus_box.y - pan) * scale)) +
        inset.top;

    // The pan can move the focused box above the window while the keyboard is
    // still animating in, so keep the rectangle the input method gets inside
    // the window.
    const SDL_Rect area{
        .x = std::clamp(area_left, 0, std::max(0, pixel_width - box_width)),
        .y = std::clamp(area_top, 0, std::max(0, pixel_height - box_height)),
        .w = box_width,
        .h = box_height,
    };

    const int cursor =
        static_cast<int>(std::lround(frame.text_focus_cursor * scale));

    if (area.x == text_area.x && area.y == text_area.y &&
        area.w == text_area.w && area.h == text_area.h &&
        cursor == text_cursor) {
        return;
    }

    SDL_SetTextInputArea(window, &area, cursor);
    text_area = area;
    text_cursor = cursor;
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

bool context::splash_frame(int width, int height, int pixel_width,
                           int pixel_height, splash_phase phase, float progress,
                           bool done) {
    impl &state = *impl_;
    const std::uint64_t now = SDL_GetTicks();

    const float delta_time =
        static_cast<float>(now - state.last_tick) / 1000.0F;

    state.last_tick = now;

    if (state.loading_started == 0) {
        state.loading_started = now;
    }

    begin_frame({.width = width, .height = height},
                {.width = pixel_width, .height = pixel_height}, delta_time);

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

void context::finish_splash() {
    impl_->splash_alpha = 0.0F;
    impl_->cover = 1.0F;
}
} // namespace manotete::engine::ui
