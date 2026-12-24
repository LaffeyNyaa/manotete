#include "manotete/tests/test_text_area_fixture.h"

#include <utility>

namespace manotete::tests {
text_area_fixture::text_area_fixture(std::string initial)
    : text(std::move(initial)), editor(frame) {
    session.frame = &frame;
    session.state = &state;
    session.text = &text;
    session.max_length = 64;
    session.focused = true;
    state.caret = text.size();
    state.anchor = text.size();

    editor.bind(session);
}

void text_area_fixture::press(std::uint32_t keycode, std::uint16_t modifiers) {
    frame.keys().set_keys({
        manotete::engine::ui::key_event{
            .keycode = keycode,
            .modifiers = modifiers,
        },
    });

    session.recorded = false;
    session.result = {};
    editor.handle_keys();
    frame.keys().clear_keys();

    if (session.result.changed) {
        state.history_text = text;
        state.history_text_valid = true;
    }
}

void text_area_fixture::fresh_frame() {
    session.recorded = false;
    session.result = {};
}
} // namespace manotete::tests
