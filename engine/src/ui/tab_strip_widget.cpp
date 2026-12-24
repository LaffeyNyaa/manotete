#include "manotete/engine/ui/tab_strip_widget.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct tab_strip_widget::impl {
    class frame *frame;
    surface_painter *painter;

    static constexpr float padding_x = 12.0F;
    static constexpr float indicator_height = 2.0F;
    static constexpr float indicator_rate = 16.0F;
    static constexpr float indicator_snap = 0.05F;

    impl(class frame &target, surface_painter &surface)
        : frame(&target), painter(&surface) {}

    struct tab_indicator_goal {
        float x = 0.0F;
        float w = 0.0F;
    };

    struct tab_layout {
        std::vector<float> text_widths;
        bool fitted = true;
        float slice = 0.0F;
    };

    [[nodiscard]] tab_layout
    measure_tabs(std::span<const std::string_view> labels, float gap,
                 const rect &row) const {
        const auto count = static_cast<float>(labels.size());

        const text_style style = make_text_style(
            theme::body_size, theme::body_text, text_align::Left);

        tab_layout result{
            .text_widths = std::vector<float>(labels.size()),
            .fitted = true,
            .slice = 0.0F,
        };

        float wanted = gap * (count - 1.0F);

        for (std::size_t index = 0; index < labels.size(); ++index) {
            result.text_widths.at(index) = painter->text().measure(
                labels.subspan(index, 1).front(), style);

            wanted += result.text_widths.at(index) + (padding_x * 2.0F);
        }

        const float equal = (row.w - (gap * (count - 1.0F))) / count;

        result.fitted = wanted <= row.w || equal <= 0.0F;
        result.slice = result.fitted ? 0.0F : equal;

        return result;
    }

    /// Eases the underline toward its goal, but a first frame adopts it
    /// outright: a tab strip that slid in from zero would animate a bar nobody
    /// has seen yet.
    void chase_indicator(widget_state &strip,
                         const tab_indicator_goal &goal) const {
        if (!strip.indicator_known) {
            strip.indicator_x = goal.x;
            strip.indicator_w = goal.w;
            strip.indicator_known = true;

            return;
        }

        strip.indicator_x = engine::core::ease(
            strip.indicator_x, {
                                   .target = goal.x,
                                   .delta_time = frame->metrics().dt(),
                                   .rate = indicator_rate,
                               });

        if (std::fabs(strip.indicator_x - goal.x) < indicator_snap) {
            strip.indicator_x = goal.x;
        }

        strip.indicator_w = engine::core::ease(
            strip.indicator_w, {
                                   .target = goal.w,
                                   .delta_time = frame->metrics().dt(),
                                   .rate = indicator_rate,
                               });

        if (std::fabs(strip.indicator_w - goal.w) < indicator_snap) {
            strip.indicator_w = goal.w;
        }
    }

    void draw_indicator(const rect &row, const widget_state &strip) const {
        if (strip.indicator_w <= 0.0F) {
            return;
        }

        painter->draw().fill_rounded(
            {
                .x = strip.indicator_x,
                .y = row.bottom() - indicator_height,
                .w = strip.indicator_w,
                .h = indicator_height,
            },
            theme::body_text, uniform_corners(indicator_height * 0.5F));
    }

    void paint_tab_label(const rect &box, std::string_view text,
                         const widget_state &state, float blend) const {
        const color label = widget_detail::text_color(
            {
                .rest = theme::secondary,
                .hover = theme::body_text,
                .lit = theme::body_text_hover,
            },
            {.hover = state.hover, .select = blend, .press = state.press});

        painter->label_centered(box, text, theme::body_size, label);
    }
};

tab_strip_widget::tab_strip_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(target, painter)) {}

tab_strip_widget::~tab_strip_widget() = default;

int tab_strip_widget::tab_strip(widget_id id, const rect &row, int selected,
                                std::span<const std::string_view> labels,
                                float gap) {
    if (labels.empty()) {
        return -1;
    }

    widget_state &strip = frame_.state(id);
    const impl::tab_layout layout = impl_->measure_tabs(labels, gap, row);

    impl::tab_indicator_goal goal{
        .x = row.x,
        .w = 0.0F,
    };

    float x = row.x;
    int picked = -1;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float text_width = layout.text_widths.at(index);

        const rect box{
            .x = x,
            .y = row.y,
            .w = layout.fitted ? text_width + (impl::padding_x * 2.0F)
                               : layout.slice,
            .h = row.h,
        };

        const widget_id item_id =
            (id * 31U) + static_cast<widget_id>(index) + 1U;

        widget_state &state = frame_.state(item_id);
        const bool chosen = std::cmp_equal(selected, index);

        const bool activated = pressable(item_id, box, state, true);
        const float blend = approach_select(state, chosen);

        if (chosen) {
            goal.x = box.x + ((box.w - text_width) * 0.5F);
            goal.w = text_width;
        }

        impl_->paint_tab_label(box, labels.subspan(index, 1).front(), state,
                               blend);

        if (activated && picked < 0) {
            picked = static_cast<int>(index);
        }

        x = box.right() + gap;
    }

    impl_->chase_indicator(strip, goal);
    impl_->draw_indicator(row, strip);

    return picked;
}
} // namespace manotete::engine::ui
