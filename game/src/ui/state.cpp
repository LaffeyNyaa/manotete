#include "manotete/game/ui/state.h"

#include <cstddef>

#include "manotete/game/ui/fade.h"

namespace manotete::game::ui {
bool preview_black::blocking() const {
    return phase != preview_black_phase::None;
}

error_admission admit_error(bool visible, bool fading, std::size_t queued) {
    if (visible) {
        return error_admission::Drop;
    }

    if (!fading) {
        return error_admission::Show;
    }

    return queued < error_queue_capacity ? error_admission::Queue
                                         : error_admission::Drop;
}

bool error_dialog_idle(bool open, const fade &error) {
    return !open && error.released();
}

bool dialog_released(const fade &value) { return value.released(); }

void state_helpers::latch_busy_kind(overlay_state &state, bool busy,
                                    bool exporting) {
    if (!busy) {
        state.busy_open = false;
        return;
    }

    if (state.busy_open) {
        return;
    }

    state.busy_open = true;
    state.busy_exporting = exporting;
}
} // namespace manotete::game::ui
