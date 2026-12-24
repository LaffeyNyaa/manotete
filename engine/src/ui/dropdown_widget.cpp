#include "manotete/engine/ui/dropdown_widget.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct dropdown_widget::impl {
    class frame *frame;
    surface_painter *painter;

    static constexpr float item_height = 38.0F;

    impl(class frame &target, surface_painter &surface)
        : frame(&target), painter(&surface) {}

    struct visible_rows {
        std::size_t begin = 0;
        std::size_t end = 0;
    };

    struct scroll_window {
        float offset = 0.0F;
        float height = 0.0F;
    };

    struct dropdown_row_geometry {
        rect row;
        rect visible_row;
        corners highlight_radius;
        bool painted = false;
    };

    struct dropdown_fade {
        float reveal = 0.0F;
        float opacity = 1.0F;
    };

    struct dropdown_view {
        rect panel;
        rect inner;
        scroll_metrics metrics;
        float alpha = 0.0F;
        float offset = 0.0F;
        float row_width = 0.0F;
    };

    struct dropdown_row_context {
        rect inner;
        visible_rows rows;
        float offset = 0.0F;
        float row_width = 0.0F;
        float corner = 0.0F;
    };

    [[nodiscard]] static visible_rows
    visible_row_range(std::size_t option_count, const scroll_window &window) {
        visible_rows range;

        const auto first =
            static_cast<std::size_t>(window.offset / item_height);

        range.begin = std::min(option_count, first);

        const auto end = static_cast<std::size_t>(
            std::ceil((window.offset + window.height) / item_height));

        range.end = std::min(option_count, end);

        return range;
    }

    /// The glide and paint of one dropdown option row. Hover and press approach
    /// even while the row is scrolled out, so a row scrolled back in never
    /// shows a stale tint, and `appear` clears the tint the frame the panel
    /// opens.
    void dropdown_row(widget_base &base, widget_id item_id,
                      const dropdown_row_geometry &geometry,
                      std::string_view text, float alpha, bool hot,
                      bool current_row, bool appear) const {
        widget_state &item_state = frame->state(item_id);

        if (appear) {
            item_state.hover = 0.0F;
        }

        base.approach_hover(item_state, hot);

        const bool held = hot && frame->pointer().buttons().down &&
                          frame->focus().pressed_id() == item_id;

        frame->approach(item_state.press, {
                                              .target = held ? 1.0F : 0.0F,
                                              .speed = card_press_speed,
                                          });

        if (!geometry.painted) {
            return;
        }

        const float blend = base.approach_select(item_state, current_row);

        const auto fade = [alpha](const color &value) {
            return value.scaled_alpha(alpha);
        };

        if (blend > 0.004F) {
            painter->draw().fill_rounded(
                geometry.visible_row, fade(theme::selected.scaled_alpha(blend)),
                geometry.highlight_radius);

            painter->draw().stroke(
                geometry.visible_row,
                fade(theme::border_strong.scaled_alpha(blend)),
                geometry.highlight_radius, theme::stroke);
        }

        if (item_state.hover > 0.004F) {
            const color highlight = mix(theme::control_hover,
                                        theme::control_press, item_state.press);

            painter->draw().fill_rounded(
                geometry.visible_row,
                fade(highlight.scaled_alpha(item_state.hover)),
                geometry.highlight_radius);
        }

        const float lit = std::max(blend, item_state.hover);

        painter->label_centered(
            geometry.row.inset({.left = 12.0F, .right = 12.0F}), text,
            theme::body_size,
            fade(mix(theme::body_text, theme::body_text_hover, lit)));
    }

    [[nodiscard]] dropdown_view
    measure_dropdown(widget_id id, const rect &value_box,
                     const std::vector<std::string> &options,
                     const dropdown_fade &fade) const {
        const float shown = std::clamp(fade.reveal, 0.0F, 1.0F);
        const float tone = std::clamp(fade.opacity, 0.0F, 1.0F);

        const rect panel = layout_engine::dropdown_panel_box(
            frame->metrics(), value_box, options.size(), shown);

        const rect inner = panel.inset(theme::stroke);
        const float content = static_cast<float>(options.size()) * item_height;
        const scroll_metrics metrics = scroll_metrics_for(inner, content);

        const float offset = frame->scrolling().update_scroll(
            id, panel, metrics, scroll_scope::Popup);

        return dropdown_view{
            .panel = panel,
            .inner = inner,
            .metrics = metrics,
            .alpha = shown * tone,
            .offset = offset,
            .row_width = scroll_content_width(inner, content),
        };
    }

    /// One option's box, its clipped remainder, and which corners of its
    /// highlight stay round because it bounds the visible run.
    [[nodiscard]] static dropdown_row_geometry
    dropdown_row_box(const dropdown_row_context &context, std::size_t index) {
        const rect row{
            .x = context.inner.x,
            .y = context.inner.y - context.offset +
                 (static_cast<float>(index) * item_height),
            .w = context.row_width,
            .h = item_height,
        };

        const bool painted =
            row.bottom() > context.inner.y && row.y < context.inner.bottom();

        const rect visible_row =
            painted ? row.intersect(context.inner) : rect{};

        const corners highlight_radius{
            .top_left = index == context.rows.begin ? context.corner : 0.0F,
            .top_right = index == context.rows.begin ? context.corner : 0.0F,
            .bottom_right =
                index + 1 == context.rows.end ? context.corner : 0.0F,
            .bottom_left =
                index + 1 == context.rows.end ? context.corner : 0.0F,
        };

        return dropdown_row_geometry{
            .row = row,
            .visible_row = visible_row,
            .highlight_radius = highlight_radius,
            .painted = painted,
        };
    }

    /// The popup's own bar, painted after the clip is released so it is never
    /// clipped by its own content, and without touching the frame's scroll
    /// depth.
    void paint_dropdown_bar(widget_id id, const dropdown_view &view) const {
        if (view.metrics.maximum <= 0.0F) {
            return;
        }

        frame->scrolling().draw_scrollbar(frame->state(id), view.metrics,
                                          {
                                              .offset = view.offset,
                                              .alpha = view.alpha,
                                          });
    }
};

dropdown_widget::dropdown_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(target, painter)) {}

dropdown_widget::~dropdown_widget() = default;

bool dropdown_widget::dropdown_button(widget_id id, const rect &box,
                                      std::string_view label, bool &open,
                                      bool enabled, float opacity) {
    widget_state &state = frame_.state(id);
    const bool activated = pressable(id, box, state, enabled);
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    if (activated) {
        open = !open;
    }

    const corners radius = uniform_corners(theme::control_radius);
    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    color face = widget_detail::with_state(theme::control, theme::control_hover,
                                           theme::control_press, state.hover,
                                           state.press);

    color line = widget_detail::with_state(theme::border, theme::border_hover,
                                           theme::border_press, state.hover,
                                           state.press);

    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    const float opened = approach_select(state, open);

    face = mix(face, theme::control_hover, opened);
    line = mix(line, theme::border_strong, opened);

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    painter_.draw().fill_rounded(box, face.scaled_alpha(alpha), radius);

    painter_.draw().stroke(box, line.scaled_alpha(alpha), radius,
                           theme::stroke);

    painter_.label_centered(
        box.inset({.left = theme::stroke, .right = theme::stroke}), label,
        theme::body_size, text.scaled_alpha(alpha));

    text_style arrow = make_text_style(
        theme::body_size,
        mix(theme::disabled_text, theme::secondary, on).scaled_alpha(alpha),
        text_align::Center);

    arrow.line_height = box.h;

    painter_.draw_text(
        {.x = box.right() - 40.0F, .y = box.y, .w = 30.0F, .h = box.h},
        "\xE2\x96\xBC", arrow);

    return activated;
}

void dropdown_widget::dropdown_panel(widget_id id, const rect &value_box,
                                     const std::vector<std::string> &options,
                                     float reveal, float opacity,
                                     std::optional<std::size_t> current,
                                     bool appear) {
    const impl::dropdown_fade fade{
        .reveal = reveal,
        .opacity = opacity,
    };

    const impl::dropdown_view view =
        impl_->measure_dropdown(id, value_box, options, fade);

    frame_.pointer().set_popup_wheel_area(view.panel);

    const corners radius = uniform_corners(theme::panel_radius);

    const auto dim = [alpha = view.alpha](const color &value) {
        return value.scaled_alpha(alpha);
    };

    painter_.draw().fill_rounded(view.panel, dim(theme::dialog), radius);

    painter_.draw().stroke(view.panel, dim(theme::border), radius,
                           theme::stroke);

    painter_.draw().push_clip(view.inner);

    const impl::dropdown_row_context context{
        .inner = view.inner,
        .rows = impl::visible_row_range(
            options.size(), {.offset = view.offset, .height = view.inner.h}),
        .offset = view.offset,
        .row_width = view.row_width,
        .corner = theme::panel_radius - theme::stroke,
    };

    for (std::size_t index = 0; index < options.size(); ++index) {
        const impl::dropdown_row_geometry geometry =
            impl::dropdown_row_box(context, index);

        const bool hot =
            geometry.painted && !frame_.focus().blocked() &&
            geometry.visible_row.contains(frame_.pointer().mouse());

        impl_->dropdown_row(*this,
                            (id * 31U) + static_cast<widget_id>(index) + 1U,
                            geometry, options.at(index), view.alpha, hot,
                            current.has_value() && index == *current, appear);
    }

    // The panel is not a scroll_area, so it pops the clip it pushed here and
    // paints its bar through the shared geometry, leaving scroll depth alone.
    painter_.draw().pop_clip();

    impl_->paint_dropdown_bar(id, view);
}

int dropdown_widget::dropdown_panel_pick(widget_id id, const rect &value_box,
                                         std::size_t option_count) {
    if (frame_.focus().blocked()) {
        return -1;
    }

    const rect panel = layout_engine::dropdown_panel_box(
        frame_.metrics(), value_box, option_count, 1.0F);

    // The panel claims the wheel here, in the screen pass, so a region drawn
    // after this pick yields in the same frame. A faded or modally covered
    // panel claims nothing.
    if (frame_.focus().interactive()) {
        frame_.pointer().set_popup_wheel_area(panel);
    }

    const rect inner = panel.inset(theme::stroke);
    const float content = static_cast<float>(option_count) * impl::item_height;

    const float maximum = std::max(0.0F, content - inner.h);

    const float scroll =
        std::clamp(frame_.state(id).scroll_shown, 0.0F, maximum);

    const float row_width = scroll_content_width(inner, content);

    const impl::visible_rows rows = impl::visible_row_range(
        option_count, {.offset = scroll, .height = inner.h});

    const widget_id first_item = (id * 31U) + 1U;
    const auto buttons = frame_.pointer().buttons();
    const point mouse = frame_.pointer().mouse();

    int picked = -1;

    for (std::size_t index = rows.begin; index < rows.end; ++index) {
        const rect item{
            .x = inner.x,
            .y = inner.y - scroll +
                 (static_cast<float>(index) * impl::item_height),
            .w = row_width,
            .h = impl::item_height,
        };

        const widget_id item_id = first_item + static_cast<widget_id>(index);

        // The row already stops short of the scrollbar gutter, so a press in
        // the bar's band is never taken as a pick of the option behind it.
        const bool hot = inner.contains(mouse) && item.contains(mouse);

        if (hot && buttons.pressed && frame_.focus().pressed_id() == 0) {
            frame_.focus().set_pressed_id(item_id);
        }

        if (buttons.released && frame_.focus().pressed_id() == item_id) {
            frame_.focus().set_pressed_id(0);

            if (hot) {
                picked = static_cast<int>(index);
            }
        }
    }

    // A press on a row that scrolled out of view still has to let the release
    // go, or that hidden row would hold the pointer for the rest of the
    // session; its id names no visible row, so the loop above never saw it.
    if (buttons.released && frame_.focus().pressed_id() >= first_item &&
        static_cast<std::size_t>(frame_.focus().pressed_id() - first_item) <
            option_count) {
        frame_.focus().set_pressed_id(0);
    }

    return picked;
}

rect dropdown_widget::dropdown_panel_box(const rect &value_box,
                                         std::size_t option_count,
                                         float reveal) const {
    return layout_engine::dropdown_panel_box(frame_.metrics(), value_box,
                                             option_count, reveal);
}
} // namespace manotete::engine::ui
