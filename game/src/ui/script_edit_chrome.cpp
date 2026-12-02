#include "mano/game/ui/script_edit_chrome.h"

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/ui/form.h"

namespace mano::game::ui::script_edit {

namespace {

using engine::ui::corners;
using engine::ui::widget_state;

constexpr float arrow_width = 30.0f;

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    return engine::ui::mix(engine::ui::mix(base, hover, hover_amount), press,
                           press_amount);
}

void reset_dropdown_scroll(frame_state &frame, widget_id id) {
    widget_state &state = frame.state(id);
    state.scroll = 0.0f;
    state.scroll_shown = 0.0f;
}

} // namespace

color faded(const color &value, float alpha) {
    return value.scaled_alpha(alpha);
}

float chrome_button_width(frame_state &frame, std::string_view label, int size,
                          float padding) {
    const text_style style = engine::ui::make_text_style(
        size, engine::ui::theme::body_text, text_align::Left);

    return frame.text->measure(label, style) +
           (padding + engine::ui::theme::stroke) * 2.0f;
}

bool chrome_button(frame_state &frame, widget_id id, const rect &box,
                   std::string_view label, float alpha, bool primary,
                   bool danger, bool enabled, int size) {
    engine::ui::button_style style;
    style.primary = primary;
    style.danger = danger;
    style.disabled = !enabled;
    style.font_size = size;
    style.align = text_align::Center;
    style.alpha = alpha;

    return engine::ui::button(frame, id, box, label, style);
}

void chrome_dropdown(frame_state &frame, widget_id id, const rect &box,
                     const std::vector<std::string> &options, int selected,
                     bool &open, float alpha, std::function<void(int)> on_pick,
                     bool enabled, bool centered, float pad_left,
                     float pad_right, float arrow_right, rect *panel_area) {
    if (selected < 0 || static_cast<std::size_t>(selected) >= options.size()) {
        selected = 0;
    }

    const bool usable = enabled && !options.empty();

    if (!usable) {
        open = false;
    }

    widget_state &state = frame.state(id);

    if (engine::ui::pressable(frame, id, box, state, usable)) {
        open = !open;
    }

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    color face =
        with_state(engine::ui::theme::control, engine::ui::theme::control_hover,
                   engine::ui::theme::control_press, state.hover, state.press);

    color line =
        with_state(engine::ui::theme::border, engine::ui::theme::border_hover,
                   engine::ui::theme::border_press, state.hover, state.press);

    color text =
        engine::ui::mix(engine::ui::theme::body_text,
                        engine::ui::theme::body_text_hover, state.hover);

    if (open) {
        face = engine::ui::theme::control_hover;
        line = engine::ui::theme::border_strong;
    }

    face = engine::ui::mix(engine::ui::theme::control_disabled, face, on);
    line = engine::ui::mix(engine::ui::theme::border_disabled, line, on);
    text = engine::ui::mix(engine::ui::theme::disabled_text, text, on);

    const color arrow = engine::ui::mix(engine::ui::theme::disabled_text,
                                        engine::ui::theme::secondary, on);

    const corners radius{engine::ui::theme::control_radius};

    frame.draw->fill_rounded(box, faded(face, alpha), radius);

    frame.draw->stroke(box, faded(line, alpha), radius,
                       engine::ui::theme::stroke);

    const rect label_box = box.inset(engine::ui::theme::stroke, 0.0f,
                                     engine::ui::theme::stroke, 0.0f);

    const rect text_box =
        centered ? label_box.inset(pad_left, 0.0f, pad_right, 0.0f) : label_box;

    const text_align align = centered ? text_align::Center : text_align::Left;

    const std::string_view shown =
        static_cast<std::size_t>(selected) < options.size()
            ? std::string_view(options[static_cast<std::size_t>(selected)])
            : std::string_view();

    frame.text->draw(
        *frame.draw, shown, text_box,
        engine::ui::make_text_style(18, faded(text, alpha), align, text_box.h));

    frame.text->draw(
        *frame.draw, "\xE2\x96\xBC",
        {box.right() - arrow_right - arrow_width, box.y, arrow_width, box.h},

        engine::ui::make_text_style(16, faded(arrow, alpha), text_align::Center,
                                    box.h));

    if (open && frame.mouse_pressed && !box.contains(frame.mouse) &&
        !engine::ui::dropdown_panel_box(frame, box, options.size(),
                                        state.reveal)
             .contains(frame.mouse)) {
        open = false;

        // The press that closes the panel must not reach the control under it.
        frame.popups.push_back([&frame] { frame.pressed_id = 0; });
    }

    const float reveal = dropdown_reveal(frame, id, open);

    if (open && reveal >= 1.0f) {
        const int picked =
            engine::ui::dropdown_panel_pick(frame, id, box, options.size());

        if (picked >= 0) {
            on_pick(picked);
            open = false;
        }
    }

    if (reveal > 0.0f) {
        frame.popups.push_back(
            [&frame, id, box, options, selected, reveal, alpha] {
                engine::ui::dropdown_panel(frame, id, box, options, selected,
                                           reveal, alpha);
            });
    }

    if (panel_area != nullptr && (open || reveal > 0.0f)) {
        *panel_area =
            engine::ui::dropdown_panel_box(frame, box, options.size(), reveal);
    }

    if (!open && reveal <= 0.0f) {
        reset_dropdown_scroll(frame, id);
    }
}

float chrome_section_title(frame_state &frame, const rect &box,
                           std::string_view title, float alpha) {
    const float offset = (box.h - 20.0f) * 0.5f;

    frame.draw->fill({box.x, box.y + offset, 3.0f, 24.0f},
                     faded(engine::ui::theme::accent, alpha));

    text_style style = engine::ui::make_text_style(
        20, faded(engine::ui::theme::body_text, alpha), text_align::Left, box.h,
        engine::ui::font_face::Title);

    frame.text->draw(*frame.draw, title,
                     {box.x + 13.0f, box.y, box.w - 13.0f, box.h}, style);

    return box.h;
}

bool chrome_checkbox(frame_state &frame, widget_id id, const rect &box,
                     bool checked, float alpha, bool enabled) {
    widget_state &state = frame.state(id);

    const bool activated =
        engine::ui::pressable(frame, id, box, state, enabled);

    if (activated) {
        checked = !checked;
    }

    const corners radius{engine::ui::theme::control_radius};

    color face = with_state(checked ? engine::ui::theme::accent
                                    : engine::ui::theme::control,
                            checked ? engine::ui::theme::accent_hover
                                    : engine::ui::theme::control_hover,
                            checked ? engine::ui::theme::accent_press
                                    : engine::ui::theme::control_press,
                            state.hover, state.press);

    color line = checked ? face : engine::ui::theme::border;

    if (!checked && state.hover > 0.0f) {
        line = engine::ui::mix(engine::ui::theme::border,
                               engine::ui::theme::border_hover, state.hover);
    }

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    face = engine::ui::mix(engine::ui::theme::control_disabled, face, on);
    line = engine::ui::mix(engine::ui::theme::border_disabled, line, on);

    frame.draw->fill_rounded(box, faded(face, alpha), radius);

    frame.draw->stroke(box, faded(line, alpha), radius,
                       engine::ui::theme::stroke);

    if (checked) {
        const color mark = engine::ui::mix(engine::ui::theme::disabled_text,
                                           engine::ui::theme::on_accent, on);

        frame.text->draw(*frame.draw, "\xE2\x88\x9A", box,
                         engine::ui::make_text_style(
                             static_cast<int>(box.h * 0.66f),
                             faded(mark, alpha), text_align::Center, box.h));
    }

    return checked;
}

} // namespace mano::game::ui::script_edit
