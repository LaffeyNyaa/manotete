#include "manotete/game/ui/dropdown_helpers.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/panel_block.h"

namespace manotete::game::ui {
void dropdown_helpers::clamp_selected(dropdown_state &state,
                                      std::size_t count) {
    if (!state.selected.has_value() || *state.selected >= count) {
        state.selected = 0;
    }
}

void dropdown_helpers::field_value(engine::ui::frame &frame, widget_id id,
                                   const rect &value_box,
                                   std::string_view shown,
                                   dropdown_state &state, bool enabled,
                                   float opacity) {
    frame.dropdowns().dropdown_button(id, value_box, shown, state.open, enabled,
                                      opacity);
}

void dropdown_helpers::field(engine::ui::frame &frame, widget_id id,
                             const rect &value_box, const lists &options,
                             dropdown_state &state,
                             const std::function<void(int)> &on_pick,
                             panel_block *covered, const dropdown_look &look) {
    const bool panel_shown = state.open || frame.state(id).reveal > 0.0F;

    std::shared_ptr<const std::vector<std::string>> shared = options.live;

    if (shared == nullptr && options.borrowed == nullptr && panel_shown) {
        shared = options.source == nullptr ? nullptr : options.source();
    }

    const std::vector<std::string> *items =
        shared != nullptr ? shared.get() : options.borrowed;

    if (items != nullptr && items->empty()) {
        return;
    }

    if (items != nullptr) {
        clamp_selected(state, items->size());
    } else if (look.shown == nullptr) {
        return;
    }

    field_value(frame, id, value_box,
                look.shown
                    ? look.shown(static_cast<int>(state.selected.value_or(0)))
                    : items->at(state.selected.value_or(0)),
                state, look.enabled, look.opacity);

    if (items == nullptr) {
        if (!state.open) {
            return;
        }

        shared = options.source == nullptr ? nullptr : options.source();

        if (shared == nullptr || shared->empty()) {
            return;
        }

        clamp_selected(state, shared->size());
        items = shared.get();
    }

    if (covered != nullptr) {
        covered->cover(state.open, value_box, items->size());
    }

    if (look.before_panel != nullptr && !look.before_panel()) {
        return;
    }

    const auto picked =
        shared != nullptr
            ? form_helpers::dropdown_animated(frame, id, value_box, shared,
                                              state, look.opacity)
            : form_helpers::dropdown_animated(frame, id, value_box, *items,
                                              state, look.opacity);

    if (picked.has_value()) {
        on_pick(static_cast<int>(*picked));
    }
}
} // namespace manotete::game::ui
