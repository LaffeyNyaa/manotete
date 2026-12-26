#ifndef MANOTETE_GAME_UI_DROPDOWN_DETAIL_H
#define MANOTETE_GAME_UI_DROPDOWN_DETAIL_H

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_types.h"

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
class panel_block;
}

namespace manotete::game::ui::detail {
/// The option list, the open animation and the button of one dropdown field,
/// shared by every overload of `form_helpers::dropdown_field`.
struct dropdown_detail {
    /// Where a dropdown field's option list lives this frame. Exactly one
    /// member is set: `live` or `borrowed` when the field has the list every
    /// frame, `source` when only the visible panel needs it, which then draws
    /// its button through `dropdown_look::shown` because no list exists on the
    /// idle frames.
    struct lists {
        std::shared_ptr<const std::vector<std::string>> live;

        const std::vector<std::string> *borrowed = nullptr;

        std::function<std::shared_ptr<const std::vector<std::string>>()> source;
    };

    /// Keeps a stored selection inside the option range, resetting it to the
    /// first option when it does not fit.
    static void clamp_selected(dropdown_state &state, std::size_t count);

    /// Shared animation and hit handling of a dropdown's option panel; `queued`
    /// runs only while the panel is visible, so the caller decides how its
    /// labels outlive this frame without copying them on every idle frame. It
    /// receives the reveal and whether the panel reappeared this frame, which
    /// the shared panel needs to drop a tint the previous visit left behind.
    /// @throws std::bad_alloc when the caller's queue allocates a popup.
    template <typename queue_type>
    static std::optional<std::size_t>
    animate(engine::ui::frame &frame, engine::ui::widget_id id,
            const engine::ui::rect &value_box, std::size_t option_count,
            dropdown_state &state, queue_type &&queued) {
        if (option_count == 0) {
            return std::nullopt;
        }

        clamp_selected(state, option_count);

        if (state.open && frame.pointer().buttons().pressed &&
            !value_box.contains(frame.pointer().mouse()) &&
            !frame.dropdowns()
                 .dropdown_panel_box(value_box, option_count,
                                     frame.state(id).reveal)
                 .contains(frame.pointer().mouse())) {
            state.open = false;

            frame.deferred().queue_popup(
                [&frame] { frame.focus().set_pressed_id(0); });
        }

        const bool appear = frame.state(id).reveal <= 0.0F;

        const float reveal =
            form_helpers::dropdown_reveal(frame, id, state.open);

        std::optional<std::size_t> picked;

        if (state.open && reveal >= 1.0F) {
            const int hit = frame.dropdowns().dropdown_panel_pick(id, value_box,
                                                                  option_count);

            if (hit >= 0) {
                picked = static_cast<std::size_t>(hit);
                state.selected = picked;
                state.open = false;
            }
        }

        if (reveal > 0.0F) {
            std::forward<queue_type>(queued)(reveal, appear);
        }

        return picked;
    }

    static void field_value(engine::ui::frame &frame, engine::ui::widget_id id,
                            const engine::ui::rect &value_box,
                            std::string_view shown, dropdown_state &state,
                            bool enabled, float opacity);

    /// Draws the whole field: the value button, the input cover and the queued
    /// option panel, resolving the list through `options` first.
    /// @throws std::bad_alloc when the panel or a popup allocates state.
    static void field(engine::ui::frame &frame, engine::ui::widget_id id,
                      const engine::ui::rect &value_box, const lists &options,
                      dropdown_state &state,
                      const std::function<void(int)> &on_pick,
                      panel_block *covered, const dropdown_look &look);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_DROPDOWN_DETAIL_H
