#include <algorithm>
#include <cmath>
#include <cstdint>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widget_scroll.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
/// Whether this surface answers the pointer this frame. A popup still obeys the
/// frame's input gates, so a dropdown under a screen fade or behind a modal
/// takes no wheel and no pan while it is meant to be quiet; `hot` already
/// carries both gates for a region.
bool owns_scroll_input(frame_state &frame, const rect &area,
                       scroll_scope scope) {
    if (scope == scroll_scope::Popup) {
        return frame.interactive && !frame.blocked &&
               area.contains(frame.mouse);
    }

    return frame.hot(area) && !frame.popup_wheel_area.contains(frame.mouse) &&
           !frame.text_scroll_area.contains(frame.mouse);
}

/// Takes a press that lands in the scrollbar's hit band: on the thumb it grabs
/// and remembers the grip, so the drag continues from exactly where the pointer
/// caught the bar; on the bare track it pages one viewport instead, because a
/// pointer aiming at the thin painted bar misses it by a few dp routinely, and
/// centering a long thumb on a near miss throws the view as badly as the old
/// thumb-press jump did.
void scrollbar_press(frame_state &frame, widget_id id, widget_state &state,
                     const scroll_metrics &metrics, const rect &hit,
                     bool &follow_pointer) {
    if (!frame.interactive || frame.blocked || !frame.mouse_pressed ||
        frame.pressed_id != 0 || !hit.contains(frame.mouse)) {
        return;
    }

    const float bar_top = scroll_metrics_bar_y(metrics, state.scroll_shown);

    const bool on_thumb = frame.mouse.y >= bar_top &&
                          frame.mouse.y < bar_top + metrics.bar_height;

    frame.pressed_id = id;

    if (on_thumb) {
        state.dragging = true;
        state.scroll_grab = frame.mouse.y - bar_top;
        follow_pointer = true;
    } else {
        const bool above = frame.mouse.y < bar_top;
        state.scroll += above ? -metrics.view.h : metrics.view.h;
    }
}

/// The wheel and the one-finger pan. A region that actually moved claims the
/// finger for the rest of the drag, so a second surface under the same touch
/// yields to it and one finger drives one surface; the grab stays off a popup
/// so the panel on top keeps its own pan once a region has yielded through the
/// stale `popup_wheel_area`, and nothing here disturbs a thumb that already
/// holds.
bool scroll_by_input(frame_state &frame, widget_id id, widget_state &state,
                     bool owns_input, scroll_scope scope) {
    bool follow_pointer = false;

    // A wheel step is not a pointer the surface has to chase, so it leaves the
    // follow flag alone and only the pan takes it.
    if (owns_input && frame.wheel != 0.0F && !frame.wheel_used) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    if (owns_input && frame.touch.panning && !state.dragging &&
        !finger_taken(frame, id)) {
        state.scroll -= frame.touch.pan_delta.y;

        follow_pointer = true;

        if (scope == scroll_scope::Region) {
            frame.touch_capture = id;
        }
    }

    return follow_pointer;
}

/// The bar itself: a press on the thumb takes the finger away from the pan, and
/// a held thumb then maps the pointer straight onto the scroll range. The grab
/// also claims the touch so no other surface reads the same drag.
bool scroll_by_bar(frame_state &frame, widget_id id, widget_state &state,
                   const scroll_metrics &metrics, bool follow_pointer) {
    const rect hit = scrollbar_hit_rect(metrics, frame.touch.finger_down);

    scrollbar_press(frame, id, state, metrics, hit, follow_pointer);

    if (state.dragging) {
        frame.touch_capture = id;
    }

    if (state.dragging && metrics.range > 0.0F) {
        state.scroll = scroll_metrics_drag_target(
            metrics, frame.mouse.y - state.scroll_grab);

        return true;
    }

    return follow_pointer;
}

/// Both ends of the scroll are clamped to the same range, then the painted
/// offset either snaps onto the target or eases toward it: the snap exists
/// because an ease that is a fraction of a pixel short drags a tail nobody can
/// see.
float settle_scroll(frame_state &frame, widget_state &state, float maximum,
                    bool follow_pointer) {
    state.scroll = std::clamp(state.scroll, 0.0F, maximum);

    state.scroll_shown = std::clamp(state.scroll_shown, 0.0F, maximum);

    if (follow_pointer ||
        std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
        state.scroll_shown = state.scroll;
    } else {
        state.scroll_shown =
            engine::core::ease(state.scroll_shown, {
                                                       .target = state.scroll,
                                                       .delta_time = frame.dt,
                                                       .rate = scroll_rate,
                                                   });
    }

    return state.scroll_shown;
}

/// A surface with nothing to scroll still holds its state at zero, and a popup
/// swallows the wheel there because it covers the surface behind it, while a
/// region leaves the wheel to the controls inside it.
void flatten_scroll(frame_state &frame, widget_state &state, const rect &area,
                    scroll_scope scope) {
    if (scope == scroll_scope::Popup && frame.interactive && !frame.blocked &&
        area.contains(frame.mouse) && frame.wheel != 0.0F) {
        frame.wheel_used = true;
    }

    state.scroll = 0.0F;
    state.scroll_shown = 0.0F;
}
} // namespace

float scroll_area(frame_state &frame, widget_id id, const rect &box,
                  float content_height) {
    widget_state &state = frame.state(id);

    const scroll_metrics metrics = scroll_metrics_for(box, content_height);

    const float offset =
        update_scroll(frame, id, state, box, metrics, scroll_scope::Region);

    frame.draw->push_clip(box);
    ++frame.scroll_depth;

    return offset;
}

void scroll_area_end(frame_state &frame, widget_id id, const rect &box,
                     const scroll_view &view, float opacity) {
    // Pop only while a `scroll_area` is open: a region that returned early and
    // never ran its end would otherwise unbalance the clip stack and clip every
    // later region. `scroll_area` and `scroll_area_end` must stay in one scope
    // with no early return between them.
    if (frame.scroll_depth > 0) {
        frame.draw->pop_clip();
        --frame.scroll_depth;
    }

    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const scroll_metrics metrics = scroll_metrics_for(box, view.content_height);

    if (metrics.maximum <= 0.0F) {
        return;
    }

    draw_scrollbar(frame, frame.state(id), metrics,
                   {
                       .offset = view.offset,
                       .alpha = alpha,
                   });
}

void scroll_reset(frame_state &frame, widget_id id) {
    widget_state &state = frame.state(id);

    state.scroll = 0.0F;
    state.scroll_shown = 0.0F;

    // A window can close the instant its scrollbar thumb is grabbed: dropping
    // the drag and its grip here stops a stale thumb from following a pointer
    // that no longer scrolls anything once the region is gone.
    state.dragging = false;
    state.scroll_grab = 0.0F;
}

void text_reset(frame_state &frame, widget_id id) {
    // The single-line field and the multi-line area share these widget_state
    // fields, so one reset serves both: `scroll_reset` clears the offset along
    // with any drag left hanging (a selection drag on a field, a thumb grab on
    // a region), and folding the caret back also collapses the selection.
    scroll_reset(frame, id);

    widget_state &state = frame.state(id);

    state.caret = 0;
    state.anchor = 0;

    // The undo history is left standing on purpose: the text area validates it
    // lazily and clears it the frame the screen binds a different buffer, so a
    // rebind cannot replay the previous entry's text, and a single-line field
    // keeps no history to begin with.
}

void scroll_reveal(frame_state &frame, widget_id id, const rect &view,
                   float content_height, const rect &item) {
    widget_state &state = frame.state(id);

    const float maximum = std::max(0.0F, content_height - view.h);

    if (maximum <= 0.0F) {
        state.scroll = 0.0F;
        state.scroll_shown = 0.0F;
        return;
    }

    // `item` is handed in already drawn at this region's current offset, the
    // same space the pointer uses, so it is short of the top when its top sits
    // above the view and short of the bottom when its bottom runs past it. Each
    // case moves by exactly the overlap; nothing eases, so the reveal lands in
    // one frame and reads only this widget's own state.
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

namespace widget_detail {
float update_scroll(frame_state &frame, widget_id id, widget_state &state,
                    const rect &area, const scroll_metrics &metrics,
                    scroll_scope scope) {
    const float maximum = metrics.maximum;

    if (maximum <= 0.0F) {
        flatten_scroll(frame, state, area, scope);
        return 0.0F;
    }

    const bool owns_input = owns_scroll_input(frame, area, scope);

    if (state.dragging && !pointer_held(frame)) {
        state.dragging = false;
    }

    const bool moved = scroll_by_input(frame, id, state, owns_input, scope);

    const bool follow_pointer = scroll_by_bar(frame, id, state, metrics, moved);

    return settle_scroll(frame, state, maximum, follow_pointer);
}
} // namespace widget_detail
} // namespace manotete::engine::ui
