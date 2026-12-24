#include "manotete/engine/ui/pointer_input.h"

namespace manotete::engine::ui {
struct pointer_input::impl {
    point mouse;
    mouse_flags buttons;
    wheel_state wheel;
    touch_gesture touch;

    /// The area an open dropdown panel takes, so the wheel is left to the
    /// popup. It is written the moment the panel's rectangle is known and the
    /// popup is queued, so a region drawn later in the same frame already
    /// yields; several popups in one frame let the last write win.
    rect popup_wheel_area{};

    /// The box of the text area that holds the focus and can scroll. A region
    /// drawn after it reads the same frame's claim; a region that encloses it
    /// draws first and so reads the previous frame's claim, which is why the
    /// value is published while the area is queued as a popup and survives the
    /// frame rather than being reset before the screen runs.
    rect text_scroll_area{};
};

pointer_input::pointer_input() : impl_(std::make_unique<impl>()) {}

pointer_input::~pointer_input() = default;

void pointer_input::set(const pointer_values &values) {
    impl_->mouse = values.mouse;
    impl_->buttons = values.buttons;
    impl_->wheel = values.wheel;
    impl_->touch = values.touch;
}

void pointer_input::set_mouse(const point &value) { impl_->mouse = value; }

void pointer_input::set_buttons(const mouse_flags &value) {
    impl_->buttons = value;
}

void pointer_input::set_wheel(const wheel_state &value) {
    impl_->wheel = value;
}

void pointer_input::set_wheel_used(bool value) { impl_->wheel.used = value; }

void pointer_input::set_touch(const touch_gesture &value) {
    impl_->touch = value;
}

void pointer_input::set_popup_wheel_area(const rect &value) {
    impl_->popup_wheel_area = value;
}

void pointer_input::set_text_scroll_area(const rect &value) {
    impl_->text_scroll_area = value;
}

void pointer_input::clear_areas() {
    impl_->popup_wheel_area = {};
    impl_->text_scroll_area = {};
}

void pointer_input::clear_pan() {
    impl_->touch.panning = false;
    impl_->touch.pan_delta = {};
}

point pointer_input::mouse() const { return impl_->mouse; }

mouse_flags pointer_input::buttons() const { return impl_->buttons; }

wheel_state pointer_input::wheel() const { return impl_->wheel; }

touch_gesture pointer_input::touch() const { return impl_->touch; }

rect pointer_input::popup_wheel_area() const { return impl_->popup_wheel_area; }

rect pointer_input::text_scroll_area() const { return impl_->text_scroll_area; }
} // namespace manotete::engine::ui
