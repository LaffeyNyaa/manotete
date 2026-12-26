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
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/script_edit_chrome_dropdown.h"
#include "manotete/game/ui/script_edit_chrome_internal_types.h"

namespace manotete::game::ui::script_edit {
namespace {
using detail::script_edit_chrome_dropdown;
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

    script_edit_chrome_dropdown::chrome_dropdown_impl(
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

    script_edit_chrome_dropdown::chrome_dropdown_impl(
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
