#include "manotete/engine/ui/surface_painter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
float approach_value(float value, float target, float step) {
    if (value == target) {
        return value;
    }

    return value < target ? std::min(target, value + step)
                          : std::max(target, value - step);
}
} // namespace

struct surface_painter::impl {
    draw_list *draw;
    text_engine *text;
    const frame_metrics *metrics;

    impl(draw_list *target, text_engine *engine, const frame_metrics &frame)
        : draw(target), text(engine), metrics(&frame) {}
};

surface_painter::surface_painter(draw_list *target, text_engine *engine,
                                 const frame_metrics &metrics)
    : impl_(std::make_unique<impl>(target, engine, metrics)) {}

surface_painter::~surface_painter() = default;

void surface_painter::panel_surface(const rect &box, const panel_look &look,
                                    float opacity) {
    const corners radius = uniform_corners(look.radius);

    impl_->draw->fill_rounded(box, look.face.scaled_alpha(opacity), radius);

    impl_->draw->stroke(box, look.line.scaled_alpha(opacity), radius,
                        theme::stroke);
}

void surface_painter::divider_h(const point &at, float length,
                                const color &line, float opacity) {
    impl_->draw->fill(
        {
            .x = at.x,
            .y = at.y,
            .w = length,
            .h = theme::stroke,
        },
        line.scaled_alpha(opacity));
}

void surface_painter::draw_text(const rect &box, std::string_view text,
                                const text_style &style) {
    impl_->text->draw(*impl_->draw, text, box, style);
}

void surface_painter::label_centered(const rect &box, std::string_view text,
                                     int size, const color &tint) {
    text_style style = make_text_style(size, tint, text_align::Center);
    style.line_height = box.h;
    draw_text(box, text, style);
}

void surface_painter::progress_bar(const rect &box, float fraction) {
    widget_detail::progress_bar_style style;
    style.radius = uniform_corners(box.h * 0.5F);
    style.track = theme::selected;
    style.border = theme::border;
    style.fill = theme::blue;
    style.text = theme::body_text;
    style.label_inset = theme::stroke;
    style.fill_floor = style.radius.top_left;

    progress_draw::draw_progress_bar(*impl_->draw, *impl_->text, box, fraction,
                                     style);
}

void surface_painter::modal_backdrop(float opacity) {
    impl_->draw->fill(impl_->metrics->viewport(),
                      theme::dim.scaled_alpha(std::clamp(opacity, 0.0F, 1.0F)));
}

void surface_painter::draw_scrollbar(widget_state &state,
                                     const scroll_metrics &metrics,
                                     const widget_detail::scrollbar_view &view,
                                     bool hot, bool dragging) {
    const float step = impl_->metrics->dt() * widget_detail::hover_speed;

    state.bar_hover = approach_value(state.bar_hover, hot ? 1.0F : 0.0F, step);

    state.bar_drag =
        approach_value(state.bar_drag, dragging ? 1.0F : 0.0F, step);

    paint_scrollbar(metrics, view, state.bar_hover, state.bar_drag);
}

void surface_painter::paint_scrollbar(const scroll_metrics &metrics,
                                      const widget_detail::scrollbar_view &view,
                                      float hover, float drag) {
    widget_detail::scrollbar_painter::paint_scrollbar(*impl_->draw, metrics,
                                                      {
                                                          .offset = view.offset,
                                                          .alpha = view.alpha,
                                                          .hover = hover,
                                                          .drag = drag,
                                                      });
}

void surface_painter::draw_caret(const rect &caret_box, float blink,
                                 float alpha) {
    if (blink <= 0.0F) {
        return;
    }

    const auto level =
        static_cast<std::uint8_t>(std::lround(blink * 255.0F * alpha));

    impl_->draw->fill(caret_box, theme::body_text.with_alpha(level));
}

draw_list &surface_painter::draw() { return *impl_->draw; }

text_engine &surface_painter::text() { return *impl_->text; }

const text_engine &surface_painter::text() const { return *impl_->text; }

rect surface_painter::viewport() const { return impl_->metrics->viewport(); }
} // namespace manotete::engine::ui
