#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

namespace mano::game::ui::script_edit {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

/** Builds the text style the editor chrome draws its labels with. */
inline text_style make_style(int size, const color &tint, text_align align,
                             float line_height = 0.0f) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;

    return style;
}

/** Applies the chrome opacity to a themed color. */
color faded(const color &value, float alpha);

/** Width of a button with the given label, text size and horizontal padding. */
float chrome_button_width(frame_state &frame, std::string_view label,
                          int size = 18, float padding = 12.0f);

/** Draws one themed button that fades with the chrome; reports a press. */
bool chrome_button(frame_state &frame, widget_id id, const rect &box,
                   std::string_view label, float alpha, bool primary = false,
                   bool danger = false, bool enabled = true, int size = 18);

/** Draws one themed dropdown that fades with the chrome; the picked index is
    applied by `on_pick` while the queued option panel draws. `panel_area`
    receives the animated panel box so the caller can keep controls behind it
    from reacting. */
void chrome_dropdown(frame_state &frame, widget_id id, const rect &box,
                     const std::vector<std::string> &options, int selected,
                     bool &open, float alpha, std::function<void(int)> on_pick,
                     bool enabled = true, bool centered = true,
                     float pad_left = 10.0f, float pad_right = 26.0f,
                     float arrow_right = 8.0f, rect *panel_area = nullptr);

/** Draws a section title with the accent bar; reports the height it used. */
float chrome_section_title(frame_state &frame, const rect &box,
                           std::string_view title, float alpha);

/** Draws a checkbox and reports the checked state it shows now. */
bool chrome_checkbox(frame_state &frame, widget_id id, const rect &box,
                     bool checked, float alpha, bool enabled = true);

} // namespace mano::game::ui::script_edit
