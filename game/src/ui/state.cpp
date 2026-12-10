#include "manotete/game/ui/state.h"

#include <cstddef>

#include "manotete/game/ui/fade.h"

namespace manotete::game::ui {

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
    return !open && error.target <= 0.0f && error.current <= 0.0f;
}

bool dialog_released(const fade &value) {
    return value.target <= 0.0f && value.current <= 0.0f;
}

void latch_busy_kind(bool busy, bool exporting, bool &latched,
                     bool &latched_exporting) {
    if (!busy) {
        latched = false;
        return;
    }

    if (latched) {
        return;
    }

    latched = true;
    latched_exporting = exporting;
}

} // namespace manotete::game::ui
