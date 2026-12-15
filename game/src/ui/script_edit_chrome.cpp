#include "manotete/game/ui/script_edit_chrome.h"

#include <algorithm>
#include <functional>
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

constexpr float arrow_width = 30.0F;

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    return engine::ui::mix(engine::ui::mix(base, hover, hover_amount), press,
                           press_amount);
}
} // namespace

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

namespace {
template <typename Animate>
void chrome_dropdown_body(frame_state &frame, widget_id id, const rect &box,
                          std::string_view shown, std::size_t count, bool empty,
                          bool &open, float alpha, bool enabled, bool centered,
                          const dropdown_insets &insets, rect *panel_area,
                          Animate &&animate,
                          const std::function<void(int)> &on_pick) {
    const bool usable = enabled && !empty;

    if (!usable) {
        open = false;
    }

    widget_state &state = frame.state(id);

    if (engine::ui::pressable(frame, id, box, state, usable)) {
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
    const float opened =
        engine::ui::widget_detail::approach_select(frame, state, open);

    face = engine::ui::mix(face, engine::ui::theme::control_hover, opened);
    line = engine::ui::mix(line, engine::ui::theme::border_strong, opened);

    face = engine::ui::mix(engine::ui::theme::control_disabled, face, on);
    line = engine::ui::mix(engine::ui::theme::border_disabled, line, on);
    text = engine::ui::mix(engine::ui::theme::disabled_text, text, on);

    const color arrow = engine::ui::mix(engine::ui::theme::disabled_text,
                                        engine::ui::theme::secondary, on);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);

    frame.draw->stroke(box, line.scaled_alpha(alpha), radius,
                       engine::ui::theme::stroke);

    const rect label_box = box.inset(engine::ui::theme::stroke, 0.0F,
                                     engine::ui::theme::stroke, 0.0F);

    const rect text_box = centered ? label_box.inset(insets.pad_left, 0.0F,
                                                     insets.pad_right, 0.0F)
                                   : label_box;

    const text_align align = centered ? text_align::Center : text_align::Left;

    frame.text->draw(*frame.draw, shown, text_box,
                     engine::ui::make_text_style(engine::ui::theme::body_size,
                                                 text.scaled_alpha(alpha),
                                                 align, text_box.h));

    frame.text->draw(*frame.draw, "\xE2\x96\xBC",
                     {
                         .x = box.right() - insets.arrow_right - arrow_width,
                         .y = box.y,
                         .w = arrow_width,
                         .h = box.h,
                     },
                     engine::ui::make_text_style(engine::ui::theme::small_size,
                                                 arrow.scaled_alpha(alpha),
                                                 text_align::Center, box.h));

    const int picked = std::forward<Animate>(animate)();

    if (picked >= 0) {
        on_pick(picked);
    }

    const float reveal = frame.state(id).reveal;

    if (panel_area != nullptr && (open || reveal > 0.0F)) {
        *panel_area = engine::ui::dropdown_panel_box(frame, box, count, reveal);
    }

    if (!open && reveal <= 0.0F) {
        engine::ui::scroll_reset(frame, id);
    }
}
} // namespace

/** The chrome's own dropdown skin: centered insets, a faded arrow and a
    reported panel area, wrapped around the shared animated panel so the option
    rows stay one implementation. */
void chrome_dropdown(frame_state &frame, widget_id id, const rect &box,
                     const std::vector<std::string> &options, int selected,
                     bool &open, float alpha,
                     const std::function<void(int)> &on_pick, bool enabled,
                     bool centered, const dropdown_insets &insets,
                     rect *panel_area) {
    if (selected < 0 || static_cast<std::size_t>(selected) >= options.size()) {
        selected = 0;
    }

    const std::string_view shown =
        static_cast<std::size_t>(selected) < options.size()
            ? std::string_view(options.at(static_cast<std::size_t>(selected)))
            : std::string_view();

    chrome_dropdown_body(
        frame, id, box, shown, options.size(), options.empty(), open, alpha,
        enabled, centered, insets, panel_area,
        [&] {
            dropdown_state choice{.open = open, .selected = selected};

            const int picked =
                dropdown_animated(frame, id, box, options, choice, alpha);

            open = choice.open;

            return picked;
        },
        on_pick);
}

void chrome_dropdown(frame_state &frame, widget_id id, const rect &box,
                     std::shared_ptr<const std::vector<std::string>> options,
                     int selected, bool &open, float alpha,
                     const std::function<void(int)> &on_pick, bool enabled,
                     bool centered, const dropdown_insets &insets,
                     rect *panel_area) {
    const std::size_t count = options == nullptr ? 0 : options->size();

    if (selected < 0 || std::cmp_greater_equal(selected, count)) {
        selected = 0;
    }

    const std::string_view shown =
        std::cmp_less(selected, count)
            ? std::string_view(
                  (*options).at(static_cast<std::size_t>(selected)))
            : std::string_view();

    chrome_dropdown_body(
        frame, id, box, shown, count, options == nullptr || options->empty(),
        open, alpha, enabled, centered, insets, panel_area,
        [&] {
            dropdown_state choice{.open = open, .selected = selected};

            const int picked =
                dropdown_animated(frame, id, box, options, choice, alpha);

            open = choice.open;

            return picked;
        },
        on_pick);
}

void close_scrolled_dropdown(const dropdown_clip &clip, bool &open) {
    if (open && clip.view.intersect(clip.value_box).empty()) {
        open = false;
    }
}

float chrome_section_title(frame_state &frame, const rect &box,
                           std::string_view title, float alpha) {
    text_style style = engine::ui::make_text_style(
        20, engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
        box.h, engine::ui::font_face::Title);

    frame.text->draw(
        *frame.draw, title,
        {.x = box.x + 13.0F, .y = box.y, .w = box.w - 13.0F, .h = box.h},
        style);

    return box.h;
}
} // namespace manotete::game::ui::script_edit
