#include <cmath>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
/// How far a tab reaches past its glyphs. The strip paints no face and no
/// stroke, so this padding is the only thing keeping a fingertip off the
/// neighbouring tab; the underline tracks the text rather than the box.
constexpr float tab_padding_x = 12.0F;

constexpr float tab_indicator_height = 2.0F;

/// How fast the underline chases the selected label. Position and width share
/// one rate so the bar eases as one shape instead of letting one edge run ahead
/// of the other.
constexpr float tab_indicator_rate = 16.0F;

/// How close to its goal the underline counts as arrived. core::ease settles
/// only far below one pixel, so the chase drags a visible tail; snapping the
/// last sliver reads as the same place on screen.
constexpr float tab_indicator_snap = 0.05F;

/// Where the underline wants to sit: the selected label's box, so the chase and
/// the snap always move the pair together and never a stale half of it.
struct tab_indicator_goal {
    float x = 0.0F;
    float w = 0.0F;
};

/// The row's measured labels plus the fit decision: labels keep their natural
/// width while the row can hold them, otherwise every tab takes an equal slice.
struct tab_layout {
    std::vector<float> text_widths;
    bool fitted = true;
    float slice = 0.0F;
};

tab_layout measure_tabs(frame_state &frame,
                        std::span<const std::string_view> labels, float gap,
                        const rect &row) {
    const auto count = static_cast<float>(labels.size());

    const text_style style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    tab_layout layout{
        .text_widths = std::vector<float>(labels.size()),
        .fitted = true,
        .slice = 0.0F,
    };

    float wanted = gap * (count - 1.0F);

    for (std::size_t index = 0; index < labels.size(); ++index) {
        layout.text_widths.at(index) =
            frame.text->measure(labels.subspan(index, 1).front(), style);

        wanted += layout.text_widths.at(index) + (tab_padding_x * 2.0F);
    }

    const float equal = (row.w - (gap * (count - 1.0F))) / count;

    layout.fitted = wanted <= row.w || equal <= 0.0F;
    layout.slice = layout.fitted ? 0.0F : equal;

    return layout;
}

/// Eases the underline toward its goal, but a first frame adopts it outright: a
/// tab strip that slid in from zero would animate a bar nobody has seen yet.
void chase_indicator(frame_state &frame, widget_state &strip,
                     const tab_indicator_goal &goal) {
    if (!strip.indicator_known) {
        strip.indicator_x = goal.x;
        strip.indicator_w = goal.w;
        strip.indicator_known = true;

        return;
    }

    strip.indicator_x = engine::core::ease(
        strip.indicator_x,
        {.target = goal.x, .delta_time = frame.dt, .rate = tab_indicator_rate});

    if (std::fabs(strip.indicator_x - goal.x) < tab_indicator_snap) {
        strip.indicator_x = goal.x;
    }

    strip.indicator_w = engine::core::ease(
        strip.indicator_w,
        {.target = goal.w, .delta_time = frame.dt, .rate = tab_indicator_rate});

    if (std::fabs(strip.indicator_w - goal.w) < tab_indicator_snap) {
        strip.indicator_w = goal.w;
    }
}

/// The underline itself, pinned to the bottom edge of the row.
void draw_indicator(frame_state &frame, const rect &row,
                    const widget_state &strip) {
    if (strip.indicator_w <= 0.0F) {
        return;
    }

    frame.draw->fill_rounded(
        {
            .x = strip.indicator_x,
            .y = row.bottom() - tab_indicator_height,
            .w = strip.indicator_w,
            .h = tab_indicator_height,
        },
        theme::body_text, uniform_corners(tab_indicator_height * 0.5F));
}

/// One tab's label: the state blend is mixed exactly once here, press last, so
/// a selected tab still visibly sinks under a finger.
void paint_tab_label(frame_state &frame, const rect &box, std::string_view text,
                     const widget_state &state, float blend) {
    const color label = text_color(
        {
            .rest = theme::secondary,
            .hover = theme::body_text,
            .lit = theme::body_text_hover,
        },
        {.hover = state.hover, .select = blend, .press = state.press});

    label_centered(frame, box, text, theme::body_size, label);
}
} // namespace

int tab_strip(frame_state &frame, widget_id id, const rect &row, int selected,
              std::span<const std::string_view> labels, float gap) {
    if (labels.empty()) {
        return -1;
    }

    widget_state &strip = frame.state(id);

    const tab_layout layout = measure_tabs(frame, labels, gap, row);

    tab_indicator_goal goal{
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
            .w = layout.fitted ? text_width + (tab_padding_x * 2.0F)
                               : layout.slice,
            .h = row.h,
        };

        const widget_id item_id =
            (id * 31U) + static_cast<widget_id>(index) + 1U;

        widget_state &state = frame.state(item_id);

        const bool chosen = std::cmp_equal(selected, index);

        const bool activated = pressable(frame, item_id, box, state, true);

        const float blend = approach_select(frame, state, chosen);

        if (chosen) {
            goal.x = box.x + ((box.w - text_width) * 0.5F);
            goal.w = text_width;
        }

        paint_tab_label(frame, box, labels.subspan(index, 1).front(), state,
                        blend);

        if (activated && picked < 0) {
            picked = static_cast<int>(index);
        }

        x = box.right() + gap;
    }

    chase_indicator(frame, strip, goal);
    draw_indicator(frame, row, strip);

    return picked;
}
} // namespace manotete::engine::ui
