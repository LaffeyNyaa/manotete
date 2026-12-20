#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widget_scroll.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

bool dropdown_button(frame_state &frame, widget_id id, const rect &box,
                     std::string_view label, bool &open, bool enabled,
                     float opacity) {
    widget_state &state = frame.state(id);
    const bool activated = pressable(frame, id, box, state, enabled);
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    if (activated) {
        open = !open;
    }

    const corners radius = uniform_corners(theme::control_radius);

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    color face = with_state(theme::control, theme::control_hover,
                            theme::control_press, state.hover, state.press);

    color line = with_state(theme::border, theme::border_hover,
                            theme::border_press, state.hover, state.press);

    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    const float opened = approach_select(frame, state, open);

    face = mix(face, theme::control_hover, opened);
    line = mix(line, theme::border_strong, opened);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    label_centered(frame,
                   box.inset({.left = theme::stroke, .right = theme::stroke}),
                   label, theme::body_size, text.scaled_alpha(alpha));

    text_style arrow = make_text_style(
        theme::body_size,
        mix(theme::disabled_text, theme::secondary, on).scaled_alpha(alpha),
        text_align::Center);

    arrow.line_height = box.h;

    frame.text->draw(
        *frame.draw, "\xE2\x96\xBC",
        {.x = box.right() - 40.0F, .y = box.y, .w = 30.0F, .h = box.h}, arrow);

    return activated;
}

namespace {
constexpr float dropdown_item_height = 38.0F;

/// Rows a panel must still show below before flipping above the button is worth
/// the change of side, so a panel that comfortably fits downward never jumps.
constexpr float dropdown_flip_minimum_rows = 3.0F;

rect dropdown_panel_rect(const frame_state &frame, float shown,
                         const rect &value_box, std::size_t option_count) {
    const auto dp_height = static_cast<float>(frame.dp_height);

    const float desired = std::min(
        320.0F,
        (static_cast<float>(option_count) * dropdown_item_height) + 2.0F);

    const float slide = (1.0F - shown) * 6.0F;

    // The panel is anchored to the safe area rather than to the window, so a
    // phone's navigation bar never covers its last option.
    const float below_top = value_box.y + 40.0F + slide;

    const float below_room = std::max(0.0F, dp_height - below_top - 8.0F);

    const float above_room = std::max(0.0F, value_box.y - 8.0F);

    // A button near the bottom of a short screen has barely any room below, so
    // the panel opens upward with its bottom resting on the button top, capped
    // to whatever space that side really has. It only flips when below cannot
    // show a few rows and above shows strictly more.
    if (below_room < std::min(desired, dropdown_item_height *
                                           dropdown_flip_minimum_rows) &&
        above_room > below_room) {
        const float height = std::min(desired, above_room);

        return {
            .x = value_box.x,
            .y = value_box.y - height - 2.0F + slide,
            .w = value_box.w,
            .h = height,
        };
    }

    return {
        .x = value_box.x,
        .y = below_top,
        .w = value_box.w,
        .h = std::min(desired, below_room),
    };
}

struct visible_rows {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/// How far a list is scrolled and how much of it shows; one value so a scroll
/// offset never shares an argument group with the option count.
struct scroll_window {
    float offset = 0.0F;
    float height = 0.0F;
};

/// The half-open row range a panel of `height` shows at `offset`, so a long
/// list only paints and hit-tests what the clip can show.
visible_rows visible_row_range(std::size_t option_count,
                               const scroll_window &window) {
    visible_rows range;

    const auto first =
        static_cast<std::size_t>(window.offset / dropdown_item_height);

    range.begin = std::min(option_count, first);

    const auto end = static_cast<std::size_t>(
        std::ceil((window.offset + window.height) / dropdown_item_height));

    range.end = std::min(option_count, end);

    return range;
}

/// One option row's geometry, bundled so a call cannot swap the painted and
/// the clipped rectangle it draws into.
struct dropdown_row_geometry {
    rect row;
    rect visible_row;
    corners highlight_radius;
    bool painted = false;
};

/// The glide and paint of one dropdown option row. Hover and press approach
/// even while the row is scrolled out, so a row scrolled back in never shows
/// a stale tint, and `appear` clears the tint the frame the panel opens so a
/// reopen never ghosts the last hovered row.
void dropdown_row(frame_state &frame, widget_id item_id,
                  const dropdown_row_geometry &geometry, std::string_view text,
                  float alpha, bool hot, bool current_row, bool appear) {
    widget_state &item_state = frame.state(item_id);

    if (appear) {
        item_state.hover = 0.0F;
    }

    approach_hover(frame, item_state, hot);

    const bool held = hot && frame.mouse_down && frame.pressed_id == item_id;

    frame.approach(item_state.press, {
                                         .target = held ? 1.0F : 0.0F,
                                         .speed = card_press_speed,
                                     });

    if (!geometry.painted) {
        return;
    }

    const float blend = approach_select(frame, item_state, current_row);

    const auto fade = [alpha](const color &value) {
        return value.scaled_alpha(alpha);
    };

    if (blend > 0.004F) {
        frame.draw->fill_rounded(geometry.visible_row,
                                 fade(theme::selected.scaled_alpha(blend)),
                                 geometry.highlight_radius);

        frame.draw->stroke(geometry.visible_row,
                           fade(theme::border_strong.scaled_alpha(blend)),
                           geometry.highlight_radius, theme::stroke);
    }

    if (item_state.hover > 0.004F) {
        const color highlight =
            mix(theme::control_hover, theme::control_press, item_state.press);

        frame.draw->fill_rounded(geometry.visible_row,
                                 fade(highlight.scaled_alpha(item_state.hover)),
                                 geometry.highlight_radius);
    }

    const float lit = std::max(blend, item_state.hover);

    label_centered(frame, geometry.row.inset({.left = 12.0F, .right = 12.0F}),
                   text, theme::body_size,
                   fade(mix(theme::body_text, theme::body_text_hover, lit)));
}
} // namespace

rect dropdown_panel_box(const frame_state &frame, const rect &value_box,
                        std::size_t option_count, float reveal) {
    return dropdown_panel_rect(frame, std::clamp(reveal, 0.0F, 1.0F), value_box,
                               option_count);
}

namespace {
/// How far the panel has opened and how faint it is: two independent drivers
/// that multiply into one alpha, kept apart so a fade-out can finish a reveal.
struct dropdown_fade {
    float reveal = 0.0F;
    float opacity = 1.0F;
};

/// The panel's measured frame: geometry plus the scroll offset the popup
/// settled on this frame, so the row loop and the bar never recompute either.
struct dropdown_view {
    rect panel;
    rect inner;
    scroll_metrics metrics;
    float alpha = 0.0F;
    float offset = 0.0F;
    float row_width = 0.0F;
};

/// What the row loop needs that is the same for every row.
struct dropdown_row_context {
    rect inner;
    visible_rows rows;
    float offset = 0.0F;
    float row_width = 0.0F;
    float corner = 0.0F;
};

dropdown_view measure_dropdown(frame_state &frame, widget_id id,
                               const rect &value_box,
                               const std::vector<std::string> &options,
                               const dropdown_fade &fade) {
    const float shown = std::clamp(fade.reveal, 0.0F, 1.0F);
    const float tone = std::clamp(fade.opacity, 0.0F, 1.0F);

    const rect panel =
        dropdown_panel_rect(frame, shown, value_box, options.size());

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(options.size()) * dropdown_item_height;

    const scroll_metrics metrics = scroll_metrics_for(inner, content);

    widget_state &state = frame.state(id);

    const float offset =
        update_scroll(frame, id, state, panel, metrics, scroll_scope::Popup);

    return dropdown_view{
        .panel = panel,
        .inner = inner,
        .metrics = metrics,
        .alpha = shown * tone,
        .offset = offset,
        .row_width = scroll_content_width(inner, content),
    };
}

/// One option's box, its clipped remainder, and which corners of its highlight
/// stay round because it bounds the visible run. Pure geometry: the clip the
/// panel pushes stays with the loop that consumes this.
dropdown_row_geometry dropdown_row_box(const dropdown_row_context &context,
                                       std::size_t index) {
    const rect row{
        .x = context.inner.x,
        .y = context.inner.y - context.offset +
             (static_cast<float>(index) * dropdown_item_height),
        .w = context.row_width,
        .h = dropdown_item_height,
    };

    const bool painted =
        row.bottom() > context.inner.y && row.y < context.inner.bottom();

    const rect visible_row = painted ? row.intersect(context.inner) : rect{};

    const corners highlight_radius{
        .top_left = index == context.rows.begin ? context.corner : 0.0F,
        .top_right = index == context.rows.begin ? context.corner : 0.0F,
        .bottom_right = index + 1 == context.rows.end ? context.corner : 0.0F,
        .bottom_left = index + 1 == context.rows.end ? context.corner : 0.0F,
    };

    return dropdown_row_geometry{
        .row = row,
        .visible_row = visible_row,
        .highlight_radius = highlight_radius,
        .painted = painted,
    };
}

/// The popup's own bar, painted after the clip is released so it is never
/// clipped by its own content, and without touching the frame's scroll depth.
void paint_dropdown_bar(frame_state &frame, widget_state &state,
                        const dropdown_view &view) {
    if (view.metrics.maximum <= 0.0F) {
        return;
    }

    draw_scrollbar(frame, state, view.metrics,
                   {
                       .offset = view.offset,
                       .alpha = view.alpha,
                   });
}
} // namespace

void dropdown_panel(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options, float reveal,
                    float opacity, std::optional<std::size_t> current,
                    bool appear) {
    const dropdown_fade fade{
        .reveal = reveal,
        .opacity = opacity,
    };

    const dropdown_view view =
        measure_dropdown(frame, id, value_box, options, fade);

    frame.popup_wheel_area = view.panel;

    const corners radius = uniform_corners(theme::panel_radius);

    const auto dim = [alpha = view.alpha](const color &value) {
        return value.scaled_alpha(alpha);
    };

    frame.draw->fill_rounded(view.panel, dim(theme::dialog), radius);

    frame.draw->stroke(view.panel, dim(theme::border), radius, theme::stroke);

    frame.draw->push_clip(view.inner);

    const dropdown_row_context context{
        .inner = view.inner,
        .rows = visible_row_range(
            options.size(), {.offset = view.offset, .height = view.inner.h}),
        .offset = view.offset,
        .row_width = view.row_width,
        .corner = theme::panel_radius - theme::stroke,
    };

    for (std::size_t index = 0; index < options.size(); ++index) {
        const dropdown_row_geometry geometry = dropdown_row_box(context, index);

        const bool hot = geometry.painted && !frame.blocked &&
                         geometry.visible_row.contains(frame.mouse);

        dropdown_row(frame, (id * 31U) + static_cast<widget_id>(index) + 1U,
                     geometry, options.at(index), view.alpha, hot,
                     current.has_value() && index == *current, appear);
    }

    // The panel is not a scroll_area, so it pops the clip it pushed here and
    // paints its bar through the shared geometry, leaving the frame's scroll
    // depth untouched.
    frame.draw->pop_clip();

    paint_dropdown_bar(frame, frame.state(id), view);
}

int dropdown_panel_pick(frame_state &frame, widget_id id, const rect &value_box,
                        std::size_t option_count) {
    if (frame.blocked) {
        return -1;
    }

    const rect panel =
        dropdown_panel_rect(frame, 1.0F, value_box, option_count);

    // The panel claims the wheel here, in the screen pass, so a region drawn
    // after this pick yields in the same frame; `dropdown_panel` republishes it
    // from the popup for the enclosing region that drew before it. A faded or
    // modally covered panel claims nothing.
    if (frame.interactive) {
        frame.popup_wheel_area = panel;
    }

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(option_count) * dropdown_item_height;

    const float maximum = std::max(0.0F, content - inner.h);

    const float scroll =
        std::clamp(frame.state(id).scroll_shown, 0.0F, maximum);

    const float row_width = scroll_content_width(inner, content);

    const visible_rows rows =
        visible_row_range(option_count, {.offset = scroll, .height = inner.h});

    const widget_id first_item = (id * 31U) + 1U;

    int picked = -1;

    for (std::size_t index = rows.begin; index < rows.end; ++index) {
        const rect item{
            .x = inner.x,
            .y = inner.y - scroll +
                 (static_cast<float>(index) * dropdown_item_height),
            .w = row_width,
            .h = dropdown_item_height,
        };

        const widget_id item_id = first_item + static_cast<widget_id>(index);

        // The row already stops short of the scrollbar gutter, so a press in
        // the bar's band is never taken as a pick of the option behind it.
        const bool hot =
            inner.contains(frame.mouse) && item.contains(frame.mouse);

        if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
            frame.pressed_id = item_id;
        }

        if (frame.mouse_released && frame.pressed_id == item_id) {
            frame.pressed_id = 0;

            if (hot) {
                picked = static_cast<int>(index);
            }
        }
    }

    // A press on a row that scrolled out of view still has to let the release
    // go, or that hidden row would hold the pointer for the rest of the
    // session; its id names no visible row, so the loop above never saw it.
    if (frame.mouse_released && frame.pressed_id >= first_item &&
        static_cast<std::size_t>(frame.pressed_id - first_item) <
            option_count) {
        frame.pressed_id = 0;
    }

    return picked;
}
} // namespace manotete::engine::ui
