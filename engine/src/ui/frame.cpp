#include "manotete/engine/ui/frame.h"

#include <algorithm>
#include <cstdint>
#include <memory>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/layout_engine.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/tab_strip_widget.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/widget_registry.h"

namespace manotete::engine::ui {
using namespace widget_detail;

struct frame::impl {
    render_targets targets;
    frame_metrics metrics;
    pointer_input pointer;
    keyboard_input keys;
    focus_state focus;
    widget_registry registry;
    deferred_layers deferred;
    layout_engine layout;
    text_edit_buffer buffer;

    explicit impl(class frame &owner) : buffer(owner) {}

    std::unique_ptr<surface_painter> surfaces;
    std::unique_ptr<button_widget> buttons;
    std::unique_ptr<text_field_widget> text_fields;
    std::unique_ptr<text_area_widget> text_areas;
    std::unique_ptr<scroll_widget> scrolling;
    std::unique_ptr<dropdown_widget> dropdowns;
    std::unique_ptr<tab_strip_widget> tab_strips;
};

frame::frame() : impl_(std::make_unique<impl>(*this)) {}

frame::~frame() = default;

void frame::attach(const render_targets &targets) {
    impl_->targets = targets;

    impl_->surfaces = std::make_unique<surface_painter>(
        targets.draw, targets.text, impl_->metrics);

    impl_->buttons = std::make_unique<button_widget>(*this, *impl_->surfaces);

    impl_->text_fields =
        std::make_unique<text_field_widget>(*this, *impl_->surfaces);

    impl_->text_areas =
        std::make_unique<text_area_widget>(*this, *impl_->surfaces);

    impl_->scrolling = std::make_unique<scroll_widget>(*this, *impl_->surfaces);

    impl_->dropdowns =
        std::make_unique<dropdown_widget>(*this, *impl_->surfaces);

    impl_->tab_strips =
        std::make_unique<tab_strip_widget>(*this, *impl_->surfaces);
}

void frame::begin(const frame_begin &input) {
    impl_->metrics.reset(input.metrics);
    impl_->pointer.set(input.pointer);
    impl_->focus.set(input.focus);
    impl_->focus.set_touch_capture(input.touch_capture);
    impl_->focus.set_focus_clicked(false);
    impl_->focus.clear_text_focus();
    impl_->deferred.clear_popups();
    impl_->layout.reset_depth();
}

bool frame::hot(const rect &area) const {
    if (!impl_->focus.interactive() || impl_->focus.blocked() || area.empty() ||
        !area.contains(impl_->pointer.mouse())) {
        return false;
    }

    return impl_->targets.draw == nullptr ||
           impl_->targets.draw->clip().contains(impl_->pointer.mouse());
}

bool frame::approach(float &value, const glide &goal) const {
    if (value == goal.target) {
        return false;
    }

    const float step = impl_->metrics.dt() * goal.speed;

    if (value < goal.target) {
        value = std::min(goal.target, value + step);
    } else {
        value = std::max(goal.target, value - step);
    }

    return true;
}

bool frame::consume_key(std::uint32_t keycode) {
    return impl_->keys.consume_key(keycode);
}

bool frame::scrollbar_hot(const scroll_metrics &metrics, bool enabled) const {
    return impl_->focus.interactive() && !impl_->focus.blocked() && enabled &&
           scrollbar_hit_rect(metrics, impl_->pointer.touch().finger_down)
               .contains(impl_->pointer.mouse());
}

widget_state &frame::state(widget_id id) { return impl_->registry.state(id); }

void frame::clear_widgets() {
    impl_->registry.clear();
    impl_->focus.set_pressed_id(0);
    impl_->focus.set_focus_id(0);
    impl_->focus.set_touch_capture(0);
    impl_->deferred.clear_popups();
    impl_->layout.reset_depth();

    // A screen switch drops the regions an old screen claimed too, or the new
    // screen's first frame would leave its wheel held by a dropdown or editor
    // that is already gone.
    impl_->pointer.clear_areas();
}

surface_painter &frame::surfaces() { return *impl_->surfaces; }

button_widget &frame::buttons() { return *impl_->buttons; }

text_field_widget &frame::text_fields() { return *impl_->text_fields; }

text_area_widget &frame::text_areas() { return *impl_->text_areas; }

scroll_widget &frame::scrolling() { return *impl_->scrolling; }

dropdown_widget &frame::dropdowns() { return *impl_->dropdowns; }

tab_strip_widget &frame::tab_strips() { return *impl_->tab_strips; }

layout_engine &frame::layout() { return impl_->layout; }

text_edit_buffer &frame::buffer() { return impl_->buffer; }

frame_metrics &frame::metrics() { return impl_->metrics; }

pointer_input &frame::pointer() { return impl_->pointer; }

keyboard_input &frame::keys() { return impl_->keys; }

focus_state &frame::focus() { return impl_->focus; }

widget_registry &frame::registry() { return impl_->registry; }

deferred_layers &frame::deferred() { return impl_->deferred; }

const surface_painter &frame::surfaces() const { return *impl_->surfaces; }

const frame_metrics &frame::metrics() const { return impl_->metrics; }

const pointer_input &frame::pointer() const { return impl_->pointer; }

const keyboard_input &frame::keys() const { return impl_->keys; }

const focus_state &frame::focus() const { return impl_->focus; }
} // namespace manotete::engine::ui
