#include "manotete/engine/ui/splash_screen.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <ranges>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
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

    const rect panel{.x = viewport.center_x() - splash_panel_width * 0.5f,
                     .y = viewport.center_y() - splash_panel_height * 0.5f,
                     .w = splash_panel_width,
                     .h = splash_panel_height};

    draw.fill_rounded(panel, theme::dialog.with_alpha(0xF5).scaled_alpha(alpha),
                      uniform_corners(theme::panel_radius));

    draw.stroke(panel, theme::border_strong.scaled_alpha(alpha),
                uniform_corners(theme::panel_radius), theme::stroke);

    text_style title;
    title.size = 24;
    title.face = font_face::Title;
    title.align = text_align::Center;
    title.tint = theme::body_text.scaled_alpha(alpha);
    title.line_height = splash_title_height;

    text.draw(draw,
              i18n::tr(phase == splash_phase::Shaders
                           ? i18n::key::shaderCompiling
                           : i18n::key::fontBaking),
              {.x = panel.x + splash_padding,
               .y = panel.y + splash_padding,
               .w = panel.w - splash_padding * 2.0f,
               .h = splash_title_height},
              title);

    const rect track{.x = panel.x + splash_padding,
                     .y = panel.y + splash_padding + splash_title_height +
                          splash_title_gap,
                     .w = panel.w - splash_padding * 2.0f,
                     .h = splash_track_height};

    widget_detail::progress_bar_style bar;
    bar.radius = uniform_corners(splash_track_radius);
    bar.track = theme::input.scaled_alpha(alpha);
    bar.border = theme::border.scaled_alpha(alpha);
    bar.fill_top = theme::accent_gradient_top.scaled_alpha(alpha);
    bar.fill_bottom = theme::accent_gradient_bottom.scaled_alpha(alpha);
    bar.text = theme::body_text.scaled_alpha(alpha);
    bar.round_percent = false;

    widget_detail::draw_progress_bar(draw, text, track, fraction, bar);
}

std::vector<std::uint32_t> splash_codepoints() {
    std::vector<std::uint32_t> splash =
        i18n::codepoints_of(i18n::tr(i18n::key::shaderCompiling));

    std::ranges::copy(i18n::codepoints_of(i18n::tr(i18n::key::fontBaking)),
                      std::back_inserter(splash));

    std::ranges::copy(std::views::iota(static_cast<std::uint32_t>('0'),
                                       static_cast<std::uint32_t>('9') + 1u),
                      std::back_inserter(splash));

    splash.push_back('%');

    std::ranges::sort(splash);
    splash.erase(std::ranges::unique(splash).begin(), splash.end());

    return splash;
}
} // namespace manotete::engine::ui
