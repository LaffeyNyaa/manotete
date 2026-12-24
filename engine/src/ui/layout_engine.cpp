#include "manotete/engine/ui/layout_engine.h"

namespace manotete::engine::ui {
struct layout_engine::impl {
    /// How many scroll regions are open this frame. `scroll_area` raises it and
    /// `scroll_area_end` only pops the clip stack while it is positive, so one
    /// region that forgot its end cannot leave every later region clipped.
    int scroll_depth = 0;
};

layout_engine::layout_engine() : impl_(std::make_unique<impl>()) {}

layout_engine::~layout_engine() = default;

void layout_engine::begin_scroll(draw_list &target, const rect &box) {
    target.push_clip(box);
    ++impl_->scroll_depth;
}

void layout_engine::end_scroll(draw_list &target) {
    if (impl_->scroll_depth > 0) {
        target.pop_clip();
        --impl_->scroll_depth;
    }
}

void layout_engine::reset_depth() { impl_->scroll_depth = 0; }

int layout_engine::scroll_depth() const { return impl_->scroll_depth; }

rect layout_engine::panel_box(const frame_metrics &metrics,
                              const panel_request &request) {
    return widget_detail::panel_box(metrics.viewport(), request);
}

rect layout_engine::dropdown_panel_box(const frame_metrics &metrics,
                                       const rect &value_box,
                                       std::size_t option_count, float reveal) {
    return widget_detail::dropdown_panel_box(metrics.viewport(), value_box,
                                             option_count, reveal);
}
} // namespace manotete::engine::ui
