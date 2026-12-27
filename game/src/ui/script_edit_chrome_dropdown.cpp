#include "manotete/game/ui/script_edit_chrome_dropdown.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::widget_state;
using engine::ui::with_state;

constexpr float arrow_width = 30.0F;
} // namespace

template <typename animate_fn>
void script_edit_chrome_dropdown::chrome_dropdown_body(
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
void script_edit_chrome_dropdown::chrome_dropdown_impl(
    frame &frame, widget_id id, const rect &box, const options_type &options,
    std::string_view shown,
    const script_edit_chrome_dropdown::dropdown_selection &selection,
    bool &open, float alpha, const std::function<void(int)> &on_pick,
    bool enabled, bool centered, const dropdown_insets &insets,
    rect *panel_area) {
    script_edit_chrome_dropdown::chrome_dropdown_body(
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

template void
script_edit_chrome_dropdown::chrome_dropdown_impl<std::vector<std::string>>(
    frame &, widget_id, const rect &, const std::vector<std::string> &,
    std::string_view, const script_edit_chrome_dropdown::dropdown_selection &,
    bool &, float, const std::function<void(int)> &, bool, bool,
    const dropdown_insets &, rect *);

template void script_edit_chrome_dropdown::chrome_dropdown_impl<
    std::shared_ptr<const std::vector<std::string>>>(
    frame &, widget_id, const rect &,
    const std::shared_ptr<const std::vector<std::string>> &, std::string_view,
    const script_edit_chrome_dropdown::dropdown_selection &, bool &, float,
    const std::function<void(int)> &, bool, bool, const dropdown_insets &,
    rect *);
} // namespace manotete::game::ui
