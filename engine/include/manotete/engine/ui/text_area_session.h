#ifndef MANOTETE_ENGINE_UI_TEXT_AREA_SESSION_H
#define MANOTETE_ENGINE_UI_TEXT_AREA_SESSION_H

#include <cstddef>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// One frame's working set of the multi-line editor: the frame, the widget and
/// the buffer it edits, plus the flags the split halves hand to each other, so
/// no half has to re-derive the geometry or rebuild the style. The targets live
/// in the frame's own state, so the session holds pointers: reference members
/// would make this aggregate non-assignable and lifetime-hostile.
struct text_area_session {
    class frame *frame = nullptr;
    widget_id id = 0;
    std::string *text = nullptr;
    widget_state *state = nullptr;
    std::size_t max_length = 0;
    bool enabled = true;

    rect box{};
    text_style style{};
    rect content{};
    float line = 0.0F;
    float row_step = 0.0F;
    float alpha = 1.0F;

    text_input_result result{};

    bool hot = false;
    bool focused = false;
    bool clicked = false;
    bool moved = false;
    bool typed = false;
    bool recorded = false;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_AREA_SESSION_H
