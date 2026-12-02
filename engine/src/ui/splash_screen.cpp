#include "mano/engine/ui/splash_screen.h"

#include <algorithm>
#include <cstdio>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"

namespace mano::engine::ui {

namespace {

constexpr float splash_panel_width = 460.0f;
constexpr float splash_panel_height = 120.0f;
constexpr float splash_padding = 24.0f;
constexpr float splash_title_height = 30.0f;
constexpr float splash_title_gap = 18.0f;
constexpr float splash_track_height = 24.0f;
constexpr float splash_track_radius = 12.0f;
constexpr float splash_fade_in_speed = 6.0f;
constexpr float splash_fade_out_speed = 4.0f;

color fade_color(const color &value, float alpha) {
    return value.with_alpha(
        static_cast<std::uint8_t>(static_cast<float>(value.a) * alpha));
}

} // namespace

void advance_splash_fade(float &alpha, float delta_time, bool shown) {
    const float target = shown ? 1.0f : 0.0f;
    const float speed = shown ? splash_fade_in_speed : splash_fade_out_speed;
    const float step = delta_time * speed;

    if (shown) {
        alpha = std::min(target, alpha + step);
    } else {
        alpha = std::max(target, alpha - step);
    }
}

void draw_splash_screen(draw_list &draw, text_engine &text,
                        const rect &viewport, float alpha, splash_phase phase,
                        float progress) {
    const float fraction = std::clamp(progress, 0.0f, 1.0f);

    draw.fill(viewport, theme::backdrop);

    const rect panel{viewport.center_x() - splash_panel_width * 0.5f,
                     viewport.center_y() - splash_panel_height * 0.5f,
                     splash_panel_width, splash_panel_height};

    draw.fill_rounded(panel, fade_color(theme::dialog.with_alpha(0xF5), alpha),
                      theme::panel_radius);

    draw.stroke(panel, fade_color(theme::border_strong, alpha),
                theme::panel_radius, theme::stroke);

    text_style title;
    title.size = 24;
    title.face = font_face::Title;
    title.align = text_align::Center;
    title.tint = fade_color(theme::body_text, alpha);
    title.line_height = splash_title_height;

    text.draw(draw,
              i18n::tr(phase == splash_phase::Shaders
                           ? i18n::key::shaderCompiling
                           : i18n::key::fontBaking),

              {panel.x + splash_padding, panel.y + splash_padding,
               panel.w - splash_padding * 2.0f, splash_title_height},

              title);

    const rect track{panel.x + splash_padding,
                     panel.y + splash_padding + splash_title_height +
                         splash_title_gap,
                     panel.w - splash_padding * 2.0f, splash_track_height};

    draw.fill_rounded(track, fade_color(theme::input, alpha),
                      splash_track_radius);

    draw.stroke(track, fade_color(theme::border, alpha), splash_track_radius,
                theme::stroke);

    if (fraction > 0.0f) {
        const rect filled{track.x, track.y, track.w * fraction, track.h};

        draw.fill_gradient(filled,
                           fade_color(theme::accent_gradient_top, alpha),
                           fade_color(theme::accent_gradient_bottom, alpha),
                           splash_track_radius);
    }

    char percent[16] = {};

    std::snprintf(percent, sizeof(percent), "%d%%",
                  static_cast<int>(fraction * 100.0f));

    text_style label;
    label.size = 14;
    label.align = text_align::Center;
    label.tint = fade_color(theme::body_text, alpha);
    label.line_height = track.h;

    text.draw(draw, percent, track, label);
}

std::vector<std::uint32_t> splash_codepoints() {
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

    return splash;
}

} // namespace mano::engine::ui
