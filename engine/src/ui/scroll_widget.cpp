#include "manotete/engine/ui/scroll_widget.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct scroll_widget::impl {
    class frame *frame;
    surface_painter *painter;

    impl(class frame &target, surface_painter &surface)
        : frame(&target), painter(&surface) {}

    /// Whether this surface answers the pointer this frame. A popup still obeys
    /// the frame's input gates, so a dropdown under a screen fade or behind a
    /// modal takes no wheel and no pan while it is meant to be quiet.
    [[nodiscard]] bool owns_scroll_input(const rect &area,
                                         scroll_scope scope) const {
        if (scope == scroll_scope::Popup) {
            return frame->focus().interactive() && !frame->focus().blocked() &&
                   area.contains(frame->pointer().mouse());
        }

        return frame->hot(area) &&
               !frame->pointer().popup_wheel_area().contains(
                   frame->pointer().mouse()) &&
               !frame->pointer().text_scroll_area().contains(
                   frame->pointer().mouse());
    }

    /// Takes a press that lands in the scrollbar's hit band: on the thumb it
    /// grabs and remembers the grip, so the drag continues from exactly where
    /// the pointer caught the bar; on the bare track it pages one viewport.
    void scrollbar_press(widget_id id, widget_state &state,
                         const scroll_metrics &metrics, const rect &hit,
                         bool &follow_pointer) const {
        const auto buttons = frame->pointer().buttons();

        if (!frame->focus().interactive() || frame->focus().blocked() ||
            !buttons.pressed || frame->focus().pressed_id() != 0 ||
            !hit.contains(frame->pointer().mouse())) {
            return;
        }

        const float bar_top = scroll_metrics_bar_y(metrics, state.scroll_shown);

        const bool on_thumb =
            frame->pointer().mouse().y >= bar_top &&
            frame->pointer().mouse().y < bar_top + metrics.bar_height;

        frame->focus().set_pressed_id(id);

        if (on_thumb) {
            state.dragging = true;
            state.scroll_grab = frame->pointer().mouse().y - bar_top;
            follow_pointer = true;
        } else {
            const bool above = frame->pointer().mouse().y < bar_top;
            state.scroll += above ? -metrics.view.h : metrics.view.h;
        }
    }

    bool scroll_by_input(widget_id id, widget_state &state, bool owns_input,
                         scroll_scope scope, bool finger_taken) const {
        bool follow_pointer = false;
        const auto wheel = frame->pointer().wheel();

        // A wheel step is not a pointer the surface has to chase, so it leaves
        // the follow flag alone and only the pan takes it.
        if (owns_input && wheel.step != 0.0F && !wheel.used) {
            state.scroll -= wheel.step * wheel_step;
            frame->pointer().set_wheel_used(true);
        }

        if (owns_input && frame->pointer().touch().panning && !state.dragging &&
            !finger_taken) {
            state.scroll -= frame->pointer().touch().pan_delta.y;

            follow_pointer = true;

            if (scope == scroll_scope::Region) {
                frame->focus().set_touch_capture(id);
            }
        }

        return follow_pointer;
    }

    bool scroll_by_bar(widget_id id, widget_state &state,
                       const scroll_metrics &metrics,
                       bool follow_pointer) const {
        const rect hit =
            scrollbar_hit_rect(metrics, frame->pointer().touch().finger_down);

        scrollbar_press(id, state, metrics, hit, follow_pointer);

        if (state.dragging) {
            frame->focus().set_touch_capture(id);
        }

        if (state.dragging && metrics.range > 0.0F) {
            state.scroll = scroll_metrics_drag_target(
                metrics, frame->pointer().mouse().y - state.scroll_grab);

            return true;
        }

        return follow_pointer;
    }

    float settle_scroll(widget_state &state, float maximum,
                        bool follow_pointer) const {
        state.scroll = std::clamp(state.scroll, 0.0F, maximum);
        state.scroll_shown = std::clamp(state.scroll_shown, 0.0F, maximum);

        if (follow_pointer || std::fabs(state.scroll_shown - state.scroll) <
                                  widget_detail::scroll_snap) {
            state.scroll_shown = state.scroll;
        } else {
            state.scroll_shown = engine::core::ease(
                state.scroll_shown, {
                                        .target = state.scroll,
                                        .delta_time = frame->metrics().dt(),
                                        .rate = widget_detail::scroll_rate,
                                    });
        }

        return state.scroll_shown;
    }

    void flatten_scroll(widget_state &state, const rect &area,
                        scroll_scope scope) const {
        const auto wheel = frame->pointer().wheel();

        if (scope == scroll_scope::Popup && frame->focus().interactive() &&
            !frame->focus().blocked() &&
            area.contains(frame->pointer().mouse()) && wheel.step != 0.0F) {
            frame->pointer().set_wheel_used(true);
        }

        state.scroll = 0.0F;
        state.scroll_shown = 0.0F;
    }
};

scroll_widget::scroll_widget(frame &target, surface_painter &painter)
    : widget_base(target, painter),
      impl_(std::make_unique<impl>(target, painter)) {}

scroll_widget::~scroll_widget() = default;

float scroll_widget::scroll_area(widget_id id, const rect &box,
                                 float content_height) {
    const scroll_metrics metrics = scroll_metrics_for(box, content_height);

    const float offset = update_scroll(id, box, metrics, scroll_scope::Region);

    frame_.layout().begin_scroll(painter_.draw(), box);

    return offset;
}

void scroll_widget::scroll_area_end(widget_id id, const rect &box,
                                    const scroll_view &view, float opacity) {
    // `begin_scroll` and `end_scroll` must stay in one scope with no early
    // return between them.
    frame_.layout().end_scroll(painter_.draw());

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);
    const scroll_metrics metrics = scroll_metrics_for(box, view.content_height);

    if (metrics.maximum <= 0.0F) {
        return;
    }

    draw_scrollbar(frame_.state(id), metrics,
                   {
                       .offset = view.offset,
                       .alpha = alpha,
                   });
}

void scroll_widget::scroll_reset(widget_id id) {
    widget_state &state = frame_.state(id);

    state.scroll = 0.0F;
    state.scroll_shown = 0.0F;

    // A window can close the instant its scrollbar thumb is grabbed: dropping
    // the drag and its grip here stops a stale thumb from following a pointer
    // that no longer scrolls anything once the region is gone.
    state.dragging = false;
    state.scroll_grab = 0.0F;
}

void scroll_widget::text_reset(widget_id id) {
    // The single-line field and the multi-line area share these widget_state
    // fields, so one reset serves both: `scroll_reset` clears the offset along
    // with any drag left hanging, and folding the caret back also collapses
    // the selection.
    scroll_reset(id);

    widget_state &state = frame_.state(id);
    state.caret = 0;
    state.anchor = 0;
}

void scroll_widget::scroll_reveal(widget_id id, const rect &view,
                                  float content_height, const rect &item) {
    widget_state &state = frame_.state(id);

    const float maximum = std::max(0.0F, content_height - view.h);

    if (maximum <= 0.0F) {
        state.scroll = 0.0F;
        state.scroll_shown = 0.0F;
        return;
    }

    // `item` is handed in already drawn at this region's current offset, so it
    // is short of the top when its top sits above the view and short of the
    // bottom when its bottom runs past it. Each case moves by exactly the
    // overlap; nothing eases, so the reveal lands in one frame.
    float offset = std::clamp(state.scroll_shown, 0.0F, maximum);

    if (item.y < view.y) {
        offset -= view.y - item.y;
    } else if (item.bottom() > view.bottom()) {
        offset += item.bottom() - view.bottom();
    }

    offset = std::clamp(offset, 0.0F, maximum);

    state.scroll = offset;
    state.scroll_shown = offset;
}

float scroll_widget::update_scroll(widget_id id, const rect &area,
                                   const scroll_metrics &metrics,
                                   scroll_scope scope) {
    widget_state &state = frame_.state(id);
    const float maximum = metrics.maximum;

    if (maximum <= 0.0F) {
        impl_->flatten_scroll(state, area, scope);
        return 0.0F;
    }

    const bool owns_input = impl_->owns_scroll_input(area, scope);

    if (state.dragging && !pointer_held()) {
        state.dragging = false;
    }

    const bool moved =
        impl_->scroll_by_input(id, state, owns_input, scope, finger_taken(id));

    const bool follow_pointer = impl_->scroll_by_bar(id, state, metrics, moved);

    return impl_->settle_scroll(state, maximum, follow_pointer);
}

void scroll_widget::draw_scrollbar(widget_state &state,
                                   const scroll_metrics &metrics,
                                   const widget_detail::scrollbar_view &view,
                                   bool enabled) {
    approach_bar(state, frame_.scrollbar_hot(metrics, enabled), state.dragging);

    painter_.draw_scrollbar(state, metrics, view,
                            frame_.scrollbar_hot(metrics, enabled),
                            state.dragging);
}
} // namespace manotete::engine::ui
