#include "manotete/game/ui/script_edit_chrome.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"

namespace manotete::game::ui::script_edit {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::widget_state;
using engine::ui::widget_detail::with_state;

constexpr float arrow_width = 30.0F;
} // namespace

bool script_edit_chrome_helpers::chrome_button(frame &frame, widget_id id,
                                               const rect &box,
                                               std::string_view label,
                                               float alpha, chrome_look look) {
    engine::ui::button_style style;
    style.primary = look.primary;
    style.danger = look.danger;
    style.disabled = !look.enabled;
    style.font_size = look.size;
    style.align = text_align::Center;
    style.alpha = alpha;

    return frame.buttons().button(id, box, label, style);
}

namespace {
/// Frame-drawing and state-mutating helpers for the script edit chrome module.
struct dropdown_selection {
    std::size_t count;
    int selected;
};

struct script_edit_chrome_local {
    template <typename animate_fn>
    static void chrome_dropdown_body(frame &frame, widget_id id,
                                     const rect &box, std::string_view shown,
                                     std::size_t count, bool empty, bool &open,
                                     float alpha, bool enabled, bool centered,
                                     const dropdown_insets &insets,
                                     rect *panel_area, animate_fn &&animate,
                                     const std::function<void(int)> &on_pick);

    template <typename options_type>
    static void
    chrome_dropdown_impl(frame &frame, widget_id id, const rect &box,
                         const options_type &options, std::string_view shown,
                         const dropdown_selection &selection, bool &open,
                         float alpha, const std::function<void(int)> &on_pick,
                         bool enabled, bool centered,
                         const dropdown_insets &insets, rect *panel_area);
};

template <typename animate_fn>
void script_edit_chrome_local::chrome_dropdown_body(
    frame &frame, widget_id id, const rect &box, std::string_view shown,
    std::size_t count, bool empty, bool &open, float alpha, bool enabled,
    bool centered, const dropdown_insets &insets, rect *panel_area,
    animate_fn &&animate, const std::function<void(int)> &on_pick) {
    const bool usable = enabled && !empty;

    if (!usable) {
        open = false;
    }

    widget_state &state = frame.state(id);

    if (frame.buttons().pressable(id, box, state, usable)) {
        open = !open;
    }

    const float on = std::clamp(state.enabled, 0.0F, 1.0F);

    color face =
        with_state(engine::ui::theme::control, engine::ui::theme::control_hover,
                   engine::ui::theme::control_press, state.hover, state.press);

    color line =
        with_state(engine::ui::theme::border, engine::ui::theme::border_hover,
                   engine::ui::theme::border_press, state.hover, state.press);

    color text =
        engine::ui::mix(engine::ui::theme::body_text,
                        engine::ui::theme::body_text_hover, state.hover);

    // The open face blends in through the widget's own glide slot, the way the
    // toolkit dropdown_button does, so the trigger never snaps when the panel
    // opens or closes.
    const float opened = frame.buttons().approach_select(state, open);

    face = engine::ui::mix(face, engine::ui::theme::control_hover, opened);
    line = engine::ui::mix(line, engine::ui::theme::border_strong, opened);

    face = engine::ui::mix(engine::ui::theme::control_disabled, face, on);
    line = engine::ui::mix(engine::ui::theme::border_disabled, line, on);
    text = engine::ui::mix(engine::ui::theme::disabled_text, text, on);

    const color arrow = engine::ui::mix(engine::ui::theme::disabled_text,
                                        engine::ui::theme::secondary, on);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.surfaces().draw().fill_rounded(box, face.scaled_alpha(alpha), radius);

    frame.surfaces().draw().stroke(box, line.scaled_alpha(alpha), radius,
                                   engine::ui::theme::stroke);

    const rect label_box = box.inset(engine::ui::theme::stroke, 0.0F,
                                     engine::ui::theme::stroke, 0.0F);

    const rect text_box = centered ? label_box.inset(insets.pad_left, 0.0F,
                                                     insets.pad_right, 0.0F)
                                   : label_box;

    const text_align align = centered ? text_align::Center : text_align::Left;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), shown, text_box,
        engine::ui::make_text_style(engine::ui::theme::body_size,
                                    text.scaled_alpha(alpha), align,
                                    text_box.h));

    frame.surfaces().text().draw(
        frame.surfaces().draw(), "\xE2\x96\xBC",
        {
            .x = box.right() - insets.arrow_right - arrow_width,
            .y = box.y,
            .w = arrow_width,
            .h = box.h,
        },
        engine::ui::make_text_style(engine::ui::theme::small_size,
                                    arrow.scaled_alpha(alpha),
                                    text_align::Center, box.h));

    const auto picked = std::forward<animate_fn>(animate)();

    if (picked.has_value()) {
        on_pick(static_cast<int>(*picked));
    }

    const float reveal = frame.state(id).reveal;

    if (panel_area != nullptr && (open || reveal > 0.0F)) {
        *panel_area = frame.dropdowns().dropdown_panel_box(box, count, reveal);
    }

    if (!open && reveal <= 0.0F) {
        frame.scrolling().scroll_reset(id);
    }
}

/// Resolves the shown label and runs the shared trigger skin and option
/// panel over either an owned or a borrowed option list.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
template <typename options_type>
void script_edit_chrome_local::chrome_dropdown_impl(
    frame &frame, widget_id id, const rect &box, const options_type &options,
    std::string_view shown, const dropdown_selection &selection, bool &open,
    float alpha, const std::function<void(int)> &on_pick, bool enabled,
    bool centered, const dropdown_insets &insets, rect *panel_area) {
    script_edit_chrome_local::chrome_dropdown_body(
        frame, id, box, shown, selection.count, selection.count == 0, open,
        alpha, enabled, centered, insets, panel_area,
        [&] {
            dropdown_state choice{
                .open = open,
                .selected = static_cast<std::size_t>(selection.selected),
            };

            const auto picked = form_helpers::dropdown_animated(
                frame, id, box, options, choice, alpha);

            open = choice.open;

            return picked;
        },
        on_pick);
}
} // namespace

/// The chrome's own dropdown skin: centered insets, a faded arrow and a
/// reported panel area, wrapped around the shared animated panel so the option
/// rows stay one implementation.
void script_edit_chrome_helpers::chrome_dropdown(
    frame &frame, widget_id id, const rect &box,
    const std::vector<std::string> &options, int selected, bool &open,
    float alpha, const std::function<void(int)> &on_pick, bool enabled,
    bool centered, const dropdown_insets &insets, rect *panel_area) {
    if (selected < 0 || static_cast<std::size_t>(selected) >= options.size()) {
        selected = 0;
    }

    const std::string_view shown =
        static_cast<std::size_t>(selected) < options.size()
            ? std::string_view(options.at(static_cast<std::size_t>(selected)))
            : std::string_view();

    script_edit_chrome_local::chrome_dropdown_impl(
        frame, id, box, options, shown,
        {.count = options.size(), .selected = selected}, open, alpha, on_pick,
        enabled, centered, insets, panel_area);
}

void script_edit_chrome_helpers::chrome_dropdown(
    frame &frame, widget_id id, const rect &box,
    const std::shared_ptr<const std::vector<std::string>> &options,
    int selected, bool &open, float alpha,
    const std::function<void(int)> &on_pick, bool enabled, bool centered,
    const dropdown_insets &insets, rect *panel_area) {
    const std::size_t count = options == nullptr ? 0 : options->size();

    if (selected < 0 || std::cmp_greater_equal(selected, count)) {
        selected = 0;
    }

    const std::string_view shown =
        std::cmp_less(selected, count)
            ? std::string_view(
                  (*options).at(static_cast<std::size_t>(selected)))
            : std::string_view();

    script_edit_chrome_local::chrome_dropdown_impl(
        frame, id, box, options, shown, {.count = count, .selected = selected},
        open, alpha, on_pick, enabled, centered, insets, panel_area);
}

float script_edit_chrome_helpers::chrome_section_title(frame &frame,
                                                       const rect &box,
                                                       std::string_view title,
                                                       float alpha) {
    text_style style = engine::ui::make_text_style(
        20, engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        box.h, engine::ui::font_face::Title);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), title,
        {.x = box.x + 13.0F, .y = box.y, .w = box.w - 13.0F, .h = box.h},
        style);

    return box.h;
}

void close_scrolled_dropdown(const dropdown_clip &clip, bool &open) {
    if (open && clip.view.intersect(clip.value_box).empty()) {
        open = false;
    }
}
} // namespace manotete::game::ui::script_edit
