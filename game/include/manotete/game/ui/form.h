#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

inline constexpr float row_gap = 12.0f;

inline constexpr float section_height = 26.0f;

inline constexpr float dialog_padding = 20.0f;
inline constexpr float dialog_title_height = 27.0f;

/** Gap between the title line and the accent line under it. */
inline constexpr float dialog_title_padding = 10.0f;

/** Distance from a modal panel's top edge to its content area. */
inline constexpr float dialog_content_top =
    dialog_padding + dialog_title_height + dialog_title_padding +
    engine::ui::theme::stroke * 2.0f;

struct row_boxes {
    rect label;
    rect control;
};

/** Splits the row starting at `top`; `label_share` is the width part the label
    takes up. */
inline row_boxes split_row(const rect &area, float top,
                           float label_share = 0.34f) {
    const float label_width = area.w * label_share;

    return {{area.x, top, label_width, engine::ui::row_height},

            {area.x + label_width, top, area.w - label_width,
             engine::ui::row_height}};
}

inline void section_title(frame_state &frame, const rect &area, float top,
                          std::string_view text) {
    const engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::section_size, engine::ui::theme::body_text,
        engine::ui::text_align::Left, section_height,
        engine::ui::font_face::Title);

    frame.draw->fill({area.x, top, 3.0f, section_height},
                     engine::ui::theme::accent);

    frame.text->draw(*frame.draw, text,
                     {area.x + 13.0f, top, area.w - 13.0f, section_height},

                     style);
}

/** The box an image of `aspect` fills inside `box` without being cropped. */
inline rect contain_box(const rect &box, float aspect) {
    if (aspect <= 0.0f || box.empty()) {
        return box;
    }

    const float box_aspect = box.w / box.h;

    if (box_aspect > aspect) {
        const float width = box.h * aspect;

        return {box.x + (box.w - width) * 0.5f, box.y, width, box.h};
    }

    const float height = box.w / aspect;

    return {box.x, box.y + (box.h - height) * 0.5f, box.w, height};
}

struct dropdown_state {
    bool open = false;
    int selected = 0;
};

inline engine::ui::text_input_result
password_field(frame_state &frame, widget_id id, const rect &box,
               std::string &text, std::size_t max_length = 0,
               float opacity = 1.0f) {
    return engine::ui::text_input(frame, id, box, text, max_length, true,
                                  opacity);
}

/** Advances the open animation and returns the reveal, 0 closed to 1 open. */
inline float dropdown_reveal(frame_state &frame, widget_id id, bool open) {
    engine::ui::widget_state &state = frame.state(id);

    frame.approach(state.reveal, open ? 1.0f : 0.0f, 14.0f);

    return state.reveal;
}

namespace dropdown_detail {

/** Shared animation and hit handling of a dropdown's option panel; `queued`
    runs only while the panel is visible, so the caller decides how its labels
    outlive this frame without copying them on every idle frame. */
template <typename Queue>
inline int animate(frame_state &frame, widget_id id, const rect &value_box,
                   std::size_t option_count, int &selected, bool &open,
                   Queue &&queued) {
    if (option_count == 0) {
        return -1;
    }

    if (selected < 0 || static_cast<std::size_t>(selected) >= option_count) {
        selected = 0;
    }

    if (open && frame.mouse_pressed && !value_box.contains(frame.mouse) &&
        !engine::ui::dropdown_panel_box(frame, value_box, option_count,
                                        frame.state(id).reveal)
             .contains(frame.mouse)) {
        open = false;

        frame.popups.push_back([&frame] { frame.pressed_id = 0; });
    }

    const float reveal = dropdown_reveal(frame, id, open);
    int picked = -1;

    if (open && reveal >= 1.0f) {
        picked =
            engine::ui::dropdown_panel_pick(frame, id, value_box, option_count);

        if (picked >= 0) {
            selected = picked;
            open = false;
        }
    }

    if (reveal > 0.0f) {
        queued(reveal);
    }

    return picked;
}

inline void field_value(frame_state &frame, widget_id id, const rect &value_box,
                        std::string_view shown, dropdown_state &state,
                        bool enabled, float opacity) {
    engine::ui::dropdown_button(frame, id, value_box, shown, state.open,
                                enabled, opacity);
}

inline void clamp_selected(dropdown_state &state, std::size_t count) {
    if (state.selected < 0 ||
        static_cast<std::size_t>(state.selected) >= count) {
        state.selected = 0;
    }
}

} // namespace dropdown_detail

/** Queues the option panel of a dropdown from options the caller keeps alive
    between frames; sharing them avoids copying the whole list into the popup
    on every frame the panel is open. */
inline int
dropdown_animated(frame_state &frame, widget_id id, const rect &value_box,
                  std::shared_ptr<const std::vector<std::string>> options,
                  int &selected, bool &open, float opacity = 1.0f) {
    const std::size_t count = options == nullptr ? 0 : options->size();

    return dropdown_detail::animate(
        frame, id, value_box, count, selected, open,
        [&frame, id, value_box, options, opacity](float reveal) {
            frame.popups.push_back(
                [&frame, id, value_box, options, reveal, opacity] {
                    engine::ui::dropdown_panel(frame, id, value_box, *options,
                                               reveal, opacity);
                });
        });
}

inline int dropdown_animated(frame_state &frame, widget_id id,
                             const rect &value_box,
                             const std::vector<std::string> &options,
                             int &selected, bool &open, float opacity = 1.0f) {
    return dropdown_detail::animate(
        frame, id, value_box, options.size(), selected, open,
        [&frame, id, value_box, &options, opacity](float reveal) {
            frame.popups.push_back(
                [&frame, id, value_box, options, reveal, opacity] {
                    engine::ui::dropdown_panel(frame, id, value_box, options,
                                               reveal, opacity);
                });
        });
}

/** Draws a dropdown value button whose option panel is queued as a popup. */
inline void
dropdown_field(frame_state &frame, widget_id id, const rect &value_box,
               std::shared_ptr<const std::vector<std::string>> options,
               dropdown_state &state, const std::function<void(int)> &on_pick,
               bool enabled = true, float opacity = 1.0f) {
    if (options == nullptr || options->empty()) {
        return;
    }

    dropdown_detail::clamp_selected(state, options->size());

    dropdown_detail::field_value(
        frame, id, value_box,
        (*options)[static_cast<std::size_t>(state.selected)], state, enabled,
        opacity);

    const int picked = dropdown_animated(frame, id, value_box, options,
                                         state.selected, state.open, opacity);

    if (picked >= 0) {
        on_pick(picked);
    }
}

inline void dropdown_field(frame_state &frame, widget_id id,
                           const rect &value_box,
                           const std::vector<std::string> &options,
                           dropdown_state &state,
                           const std::function<void(int)> &on_pick,
                           bool enabled = true, float opacity = 1.0f) {
    if (options.empty()) {
        return;
    }

    dropdown_detail::clamp_selected(state, options.size());

    dropdown_detail::field_value(
        frame, id, value_box, options[static_cast<std::size_t>(state.selected)],
        state, enabled, opacity);

    const int picked = dropdown_animated(frame, id, value_box, options,
                                         state.selected, state.open, opacity);

    if (picked >= 0) {
        on_pick(picked);
    }
}

/** Draws a modal panel with its title bar and returns the area its content
    starts in; the first row begins one `row_gap` below the returned top. */
inline rect dialog_panel(frame_state &frame, const rect &box,
                         std::string_view title, float opacity = 1.0f) {
    const engine::ui::corners radius{engine::ui::theme::panel_radius};
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_gradient(
        box, engine::ui::theme::dialog_top.scaled_alpha(alpha),
        engine::ui::theme::dialog_bottom.scaled_alpha(alpha), radius);

    frame.draw->stroke(box,
                       engine::ui::theme::border_strong.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    const float inset = dialog_padding + engine::ui::theme::stroke;
    const float content_x = box.x + inset;
    const float content_w = box.w - inset * 2.0f;
    const float title_top = box.y + inset;

    engine::ui::text_style style = engine::ui::make_text_style(
        engine::ui::theme::section_size,
        engine::ui::theme::body_text.scaled_alpha(alpha),
        engine::ui::text_align::Left, dialog_title_height,
        engine::ui::font_face::Title);

    frame.text->draw(*frame.draw, title,
                     {content_x, title_top, content_w, dialog_title_height},

                     style);

    const float line_y = title_top + dialog_title_height + dialog_title_padding;

    frame.draw->fill({content_x, line_y, content_w, engine::ui::theme::stroke},
                     engine::ui::theme::accent_line.scaled_alpha(alpha));

    const float top = box.y + dialog_content_top;

    return {content_x, top, content_w, box.bottom() - inset - top};
}

enum class dialog_action { None, Confirm, Cancel };

/** Draws the confirm and cancel buttons of a dialog footer, confirm first. A
    popup drawn over a screen that uses the same footer takes its own widget
   ids: sharing them would reuse the hidden footer's press animation and let it
   eat the popup's click first. */
inline dialog_action
dialog_footer(frame_state &frame, const rect &area, std::string_view confirm,
              std::string_view cancel, bool confirm_primary = false,
              bool confirm_enabled = true, float opacity = 1.0f,
              widget_id confirm_id = widget_key("dialog-confirm"),
              widget_id cancel_id = widget_key("dialog-cancel")) {
    constexpr float gap = 8.0f;

    const float width = (area.w - gap) * 0.5f;

    engine::ui::button_style primary;
    primary.primary = confirm_primary;
    primary.disabled = !confirm_enabled;
    primary.alpha = opacity;

    if (engine::ui::button(frame, confirm_id, {area.x, area.y, width, area.h},

                           confirm, primary)) {
        return dialog_action::Confirm;
    }

    engine::ui::button_style secondary;
    secondary.alpha = opacity;

    if (engine::ui::button(frame, cancel_id,
                           {area.x + width + gap, area.y, width, area.h},

                           cancel, secondary)) {
        return dialog_action::Cancel;
    }

    return dialog_action::None;
}

/** Whether a footer resolved to confirm, counting Enter as confirm. */
inline bool dialog_confirmed(frame_state &frame, bool confirm_button) {
    return confirm_button || enter_pressed(frame);
}

/** Whether a footer resolved to cancel, counting Escape and Android Back as
    cancel. */
inline bool dialog_cancelled(frame_state &frame, bool cancel_button) {
    return cancel_button || escape_pressed(frame);
}

} // namespace manotete::game::ui
