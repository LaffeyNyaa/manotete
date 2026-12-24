#include "manotete/engine/ui/focus_state.h"

namespace manotete::engine::ui {
struct focus_state::impl {
    focus_flags flags;
    focus_ids ids;
    text_focus text;
};

focus_state::focus_state() : impl_(std::make_unique<impl>()) {}

focus_state::~focus_state() = default;

void focus_state::set(const focus_flags &values) { impl_->flags = values; }

void focus_state::set_interactive(bool value) {
    impl_->flags.interactive = value;
}

void focus_state::set_blocked(bool value) { impl_->flags.blocked = value; }

void focus_state::set_pressed_id(widget_id value) {
    impl_->ids.pressed = value;
}

void focus_state::set_focus_id(widget_id value) { impl_->ids.focused = value; }

void focus_state::set_focus_clicked(bool value) {
    impl_->flags.focus_clicked = value;
}

void focus_state::set_touch_capture(widget_id value) {
    impl_->ids.touch_capture = value;
}

void focus_state::set_text_focus(const text_focus &value) {
    impl_->text = value;
}

void focus_state::clear_text_focus() { impl_->text = text_focus{}; }

void focus_state::sweep_end(bool released, bool pressed) {
    if (released) {
        impl_->ids.pressed = 0;
    }

    if (pressed && !impl_->flags.focus_clicked) {
        impl_->ids.focused = 0;
    }
}

focus_flags focus_state::flags() const { return impl_->flags; }

focus_ids focus_state::ids() const { return impl_->ids; }

text_focus focus_state::focused_text() const { return impl_->text; }

bool focus_state::interactive() const { return impl_->flags.interactive; }

bool focus_state::blocked() const { return impl_->flags.blocked; }

bool focus_state::focus_clicked() const { return impl_->flags.focus_clicked; }

widget_id focus_state::pressed_id() const { return impl_->ids.pressed; }

widget_id focus_state::focus_id() const { return impl_->ids.focused; }

widget_id focus_state::touch_capture() const {
    return impl_->ids.touch_capture;
}

widget_id focus_state::text_focus_id() const { return impl_->text.id; }

rect focus_state::text_focus_box() const { return impl_->text.box; }

float focus_state::text_focus_cursor() const { return impl_->text.cursor; }

rect focus_state::text_focus_caret() const { return impl_->text.caret; }
} // namespace manotete::engine::ui
