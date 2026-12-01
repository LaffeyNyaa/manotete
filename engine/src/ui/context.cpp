#include "mano/engine/ui/context.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/keyboard.h"
#include "mano/engine/ui/scale_policy.h"
#include "mano/engine/ui/widgets.h"

#include "touch_input.h"

namespace mano::engine::ui {

namespace {

constexpr gpu::texture_id texture_none = gpu::texture_none;
constexpr float maximum_frame_time = 0.1f;
constexpr float minimum_loading_time = 0.35f;
constexpr float keyboard_margin = 12.0f;
constexpr float keyboard_pan_speed = 2600.0f;

float clamp_delta(float delta_time) {
    if (!(delta_time > 0.0f)) {
        return 0.0f;
    }

    return std::min(delta_time, maximum_frame_time);
}

} // namespace

struct context::impl {
    gpu::renderer *gpu = nullptr;
    text_engine text;
    draw_list draw;
    frame_state frame;
    gpu::texture_id white = texture_none;

    float scale = 1.0f;
    float delta_time = 0.0f;
    int dp_width = 0;
    int dp_height = 0;
    int pixel_width = 0;
    int pixel_height = 0;

    point pending_mouse;
    bool pending_mouse_valid = false;
    bool pending_mouse_normalized = false;
    bool pending_left_down = false;
    bool pending_left_up = false;
    bool pending_right_down = false;
    bool pending_middle_down = false;
    bool pending_middle_up = false;
    float pending_wheel = 0.0f;
    bool left_down = false;
    bool middle_down = false;
    std::vector<key_event> pending_keys;
    std::string pending_text;
    std::string pending_composition;
    touch_detail::state touch;

    float cover = 0.0f;
    float splash_alpha = 0.0f;
    std::uint64_t last_tick = 0;
    std::uint64_t loading_started = 0;
    SDL_Rect text_area{};
    int text_cursor = -1;
    bool text_active = false;

    point mouse_dp;
    rect focus_box{};
    rect focus_caret{};
    bool focus_active = false;
    float pan = 0.0f;

    impl(gpu::renderer &target) : gpu(&target), text(target) {
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

        const std::uint8_t pixel[4] = {255, 255, 255, 255};
        white = gpu->texture_create_rgba8(pixel, 1, 1);

        if (white == texture_none) {
            throw std::runtime_error("failed to create the white texture");
        }

        last_tick = SDL_GetTicks();
    }

    ~impl() { gpu->texture_destroy(white); }

    void resize(int width, int height, int pixels_wide, int pixels_tall) {
        pixel_width = pixels_wide > 0 ? pixels_wide : width;
        pixel_height = pixels_tall > 0 ? pixels_tall : height;

        scale = target_ui_scale(pixel_width, pixel_height);

        if (scale <= 0.0f) {
            scale = 1.0f;
        }

        dp_width = std::max(1, static_cast<int>(std::lround(
                                   static_cast<float>(pixel_width) / scale)));

        dp_height = std::max(1, static_cast<int>(std::lround(
                                    static_cast<float>(pixel_height) / scale)));

        text.set_scale(scale);
    }

    point mouse_in_dp() const {
        point result = pending_mouse;

        if (pending_mouse_normalized) {
            result.x *= static_cast<float>(pixel_width);
            result.y *= static_cast<float>(pixel_height);
        }

        result.x /= scale;
        result.y /= scale;
        return result;
    }

    point touch_in_dp(point normalized) const {
        normalized.x *= static_cast<float>(pixel_width);
        normalized.y *= static_cast<float>(pixel_height);
        normalized.x /= scale;
        normalized.y /= scale;
        return normalized;
    }

    void advance_splash_fade(bool shown);

    void draw_splash_panel(std::string_view title_text, float fraction);

    void sync_text_input();

    void update_pan();
};

context::context(gpu::renderer &target)
    : impl_(std::make_unique<impl>(target)) {}

context::~context() = default;

void context::handle_event(const SDL_Event &event) {
    impl &state = *impl_;

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        state.pending_mouse = {event.motion.x, event.motion.y};
        state.pending_mouse_valid = true;
        state.pending_mouse_normalized = false;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        state.pending_mouse = {event.button.x, event.button.y};
        state.pending_mouse_valid = true;
        state.pending_mouse_normalized = false;

        if (event.button.button == SDL_BUTTON_LEFT) {
            state.pending_left_down = true;
            state.left_down = true;
        } else if (event.button.button == SDL_BUTTON_RIGHT) {
            state.pending_right_down = true;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            state.pending_middle_down = true;
            state.middle_down = true;
        }

        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:

        if (event.button.button == SDL_BUTTON_LEFT) {
            state.pending_left_up = true;
            state.left_down = false;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            state.pending_middle_up = true;
            state.middle_down = false;
        }

        break;
    case SDL_EVENT_MOUSE_WHEEL:
        state.pending_wheel += event.wheel.y;
        break;

    case SDL_EVENT_KEY_DOWN: {
        const auto modifiers = static_cast<std::uint16_t>(event.key.mod);

        state.pending_keys.push_back(
            {event.key.key, modifiers, event.key.repeat});

        break;
    }
    case SDL_EVENT_KEY_UP:
        break;
    case SDL_EVENT_TEXT_INPUT:
        state.pending_text += event.text.text;
        break;
    case SDL_EVENT_TEXT_EDITING:
        state.pending_composition = event.edit.text;
        break;

    case SDL_EVENT_FINGER_DOWN: {
        const point position =
            state.touch_in_dp({event.tfinger.x, event.tfinger.y});

        const bool first = state.touch.count == 0;

        touch_detail::down(
            state.touch, event.tfinger.fingerID, position,
            static_cast<std::uint64_t>(event.tfinger.timestamp / 1000000u));

        state.pending_mouse = position;
        state.pending_mouse_valid = true;
        state.pending_mouse_normalized = false;

        if (first) {
            state.pending_left_down = true;
            state.pending_left_up = false;
            state.left_down = true;
        }

        break;
    }

    case SDL_EVENT_FINGER_MOTION: {
        const point position =
            state.touch_in_dp({event.tfinger.x, event.tfinger.y});

        touch_detail::move(state.touch, event.tfinger.fingerID, position);

        if (state.touch.count > 0 &&
            state.touch.fingers[0].id == event.tfinger.fingerID) {
            state.pending_mouse = position;
            state.pending_mouse_valid = true;
            state.pending_mouse_normalized = false;
        }

        break;
    }

    case SDL_EVENT_FINGER_UP: {
        touch_detail::up(state.touch, event.tfinger.fingerID);
        state.pending_left_up = state.touch.tap_pending;
        state.left_down = false;
        break;
    }
    case SDL_EVENT_FINGER_CANCELED:
        touch_detail::cancel(state.touch);
        state.pending_left_up = false;
        state.left_down = false;
        break;
    default:
        break;
    }
}

void context::begin_frame(int width, int height, int pixel_width,
                          int pixel_height, float delta_time) {
    impl &state = *impl_;
    state.delta_time = clamp_delta(delta_time);
    state.resize(width, height, pixel_width, pixel_height);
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

    frame.viewport = {0.0f, 0.0f, static_cast<float>(state.dp_width),
                      static_cast<float>(state.dp_height)};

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
    frame.keys = std::move(state.pending_keys);
    frame.text_input = std::move(state.pending_text);
    frame.composition = std::move(state.pending_composition);
    frame.interactive = true;
    frame.blocked = state.cover > 0.01f;
    frame.popups.clear();
    frame.focus_clicked = false;
    frame.text_focus_id = 0;
    frame.text_focus_box = {};
    frame.text_focus_cursor = 0.0f;
    frame.text_focus_caret = {};

    if (gestures.suppress_click || gestures.long_pressed) {
        frame.pressed_id = 0;
    }

    state.pending_left_down = false;
    state.pending_left_up = false;
    state.pending_right_down = false;
    state.pending_middle_down = false;
    state.pending_middle_up = false;
    state.pending_wheel = 0.0f;
    state.pending_keys.clear();
    state.pending_text.clear();
    state.pending_composition.clear();

    state.draw.begin(state.white);

    state.draw.set_viewport(frame.viewport, state.pixel_width,
                            state.pixel_height);
}

void context::end_frame() {
    impl &state = *impl_;
    frame_state &frame = state.frame;

    frame.interactive = true;
    frame.blocked = false;

    // The screen reads this area from the previous frame, because popups paint
    // after it; clearing here keeps a closed dropdown from blocking the wheel.
    frame.popup_wheel_area = {};

    // Popups may queue further popups while they run; each sweep draws a layer
    // above the previous one instead of invalidating the list being iterated.
    while (!frame.popups.empty()) {
        std::vector<std::function<void()>> layer;
        layer.swap(frame.popups);

        for (const auto &popup : layer) {
            popup();
        }
    }

    // Popups see this frame's release before the press is consumed, or a
    // control inside a popup could never complete its click.
    if (frame.mouse_released) {
        frame.pressed_id = 0;
    }

    if (frame.mouse_pressed && !frame.focus_clicked) {
        frame.focus_id = 0;
    }

    if (state.cover > 0.0f) {
        state.draw.fill(frame.viewport,
                        theme::backdrop.with_alpha(static_cast<std::uint8_t>(
                            std::clamp(state.cover, 0.0f, 1.0f) * 255.0f)));
    }

    const auto readouts = std::move(frame.readouts);

    for (const auto &readout : readouts) {
        readout();
    }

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

    // The pan can move the focused box above the window while the keyboard is
    // still animating in, so keep the rectangle the input method gets inside
    // the window.
    const SDL_Rect area{std::clamp(static_cast<int>(std::lround(
                                       frame.text_focus_box.x * scale)),
                                   0, std::max(0, pixel_width - box_width)),

                        std::clamp(static_cast<int>(std::lround(
                                       (frame.text_focus_box.y - pan) * scale)),
                                   0, std::max(0, pixel_height - box_height)),

                        box_width, box_height};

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

    float target = 0.0f;

    if (focus_active && keyboard_pixels > 0) {
        const float keyboard =
            static_cast<float>(keyboard_pixels) / static_cast<float>(scale);

        const float visible_bottom = static_cast<float>(dp_height) - keyboard;

        const rect &anchor = focus_caret.empty() ? focus_box : focus_caret;

        target =
            std::max(0.0f, anchor.bottom() + keyboard_margin - visible_bottom);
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
    state.gpu->draw_ui_prepare(state.pixel_width, state.pixel_height);
    state.draw.submit(*state.gpu, state.scale);
}

frame_state &context::frame() { return impl_->frame; }

void context::clear_widgets() {
    impl_->frame.widgets.clear();
    impl_->frame.pressed_id = 0;
    impl_->frame.focus_id = 0;
    impl_->frame.popups.clear();
}

float context::scale() const { return impl_->scale; }

int context::width() const { return impl_->dp_width; }

int context::height() const { return impl_->dp_height; }

void context::reset_text_cache() { impl_->text.clear(); }

void context::set_cover(float alpha) { impl_->cover = alpha; }

float context::cover() const { return impl_->cover; }

void context::impl::advance_splash_fade(bool shown) {
    const float target = shown ? 1.0f : 0.0f;
    const float speed = shown ? 6.0f : 4.0f;
    const float step = delta_time * speed;

    if (splash_alpha < target) {
        splash_alpha = std::min(target, splash_alpha + step);
    } else if (splash_alpha > target) {
        splash_alpha = std::max(target, splash_alpha - step);
    }
}

void context::impl::draw_splash_panel(std::string_view title_text,
                                      float fraction) {
    const auto fade = [alpha = splash_alpha](color value) {
        return value.with_alpha(
            static_cast<std::uint8_t>(static_cast<float>(value.a) * alpha));
    };

    draw.fill(frame.viewport, theme::backdrop);

    const rect panel{frame.viewport.center_x() - 230.0f,
                     frame.viewport.center_y() - 60.0f, 460.0f, 120.0f};

    draw.fill_rounded(panel, fade(theme::dialog.with_alpha(0xF5)),
                      theme::panel_radius);

    draw.stroke(panel, fade(theme::border_strong), theme::panel_radius,
                theme::stroke);

    text_style title;
    title.size = 24;
    title.face = font_face::Title;
    title.align = text_align::Center;
    title.tint = fade(theme::body_text);
    title.line_height = 30.0f;

    text.draw(draw, title_text,
              {panel.x + 24.0f, panel.y + 24.0f, panel.w - 48.0f, 30.0f},

              title);

    const rect track{panel.x + 24.0f, panel.y + 24.0f + 30.0f + 18.0f,
                     panel.w - 48.0f, 24.0f};

    draw.fill_rounded(track, fade(theme::input), 12.0f);
    draw.stroke(track, fade(theme::border), 12.0f, theme::stroke);

    if (fraction > 0.0f) {
        const rect filled{track.x, track.y, track.w * fraction, track.h};

        draw.fill_gradient(filled, fade(theme::accent_gradient_top),
                           fade(theme::accent_gradient_bottom), 12.0f);
    }

    char percent[16] = {};

    std::snprintf(percent, sizeof(percent), "%d%%",
                  static_cast<int>(fraction * 100.0f));

    text_style label;
    label.size = 14;
    label.align = text_align::Center;
    label.tint = fade(theme::body_text);
    label.line_height = track.h;

    text.draw(draw, percent, track, label);
}

void context::begin_splash_text() {
    std::vector<std::uint32_t> splash =
        i18n::codepoints_of(i18n::tr(i18n::key::shaderCompiling));

    for (const std::uint32_t codepoint :
         i18n::codepoints_of(i18n::tr(i18n::key::fontBaking))) {
        splash.push_back(codepoint);
    }

    for (std::uint32_t digit = '0'; digit <= '9'; ++digit) {
        splash.push_back(digit);
    }

    splash.push_back('%');

    std::sort(splash.begin(), splash.end());
    splash.erase(std::unique(splash.begin(), splash.end()), splash.end());

    impl_->text.prebake_now(splash);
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

bool context::splash_frame(int width, int height, int pixel_width,
                           int pixel_height, splash_phase phase, float progress,
                           bool done) {
    impl &state = *impl_;
    const std::uint64_t now = SDL_GetTicks();

    const float delta_time =
        static_cast<float>(now - state.last_tick) / 1000.0f;

    state.last_tick = now;

    if (state.loading_started == 0) {
        state.loading_started = now;
    }

    begin_frame(width, height, pixel_width, pixel_height, delta_time);

    const float shown_time =
        static_cast<float>(now - state.loading_started) / 1000.0f;

    state.advance_splash_fade(!done || shown_time < minimum_loading_time);

    state.draw_splash_panel(i18n::tr(phase == splash_phase::Shaders
                                         ? i18n::key::shaderCompiling
                                         : i18n::key::fontBaking),
                            progress);

    end_frame();
    render();
    state.gpu->present();

    return state.splash_alpha > 0.0f;
}

void context::finish_splash() {
    impl_->splash_alpha = 0.0f;
    impl_->cover = 1.0f;
}

} // namespace mano::engine::ui
