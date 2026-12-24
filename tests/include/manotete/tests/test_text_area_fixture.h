#ifndef MANOTETE_TESTS_TEST_TEXT_AREA_FIXTURE_H
#define MANOTETE_TESTS_TEST_TEXT_AREA_FIXTURE_H

#include <cstdint>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_area_editor.h"
#include "manotete/engine/ui/text_area_session.h"

namespace manotete::tests {
/// Owns what the editor only points at, so no case can dangle.
struct text_area_fixture {
    class manotete::engine::ui::frame frame;
    manotete::engine::ui::widget_state state;
    std::string text;
    manotete::engine::ui::text_area_editor editor;
    manotete::engine::ui::text_area_session session;

    explicit text_area_fixture(std::string initial = "start");

    /// One frame with the area holding the keyboard. The widget re-tracks the
    /// buffer after an edit, which is what its draw pass does on a change.
    void press(std::uint32_t keycode, std::uint16_t modifiers = 0);

    /// The start of a frame in which the screen rather than the area edited.
    void fresh_frame();
};
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_TEXT_AREA_FIXTURE_H
