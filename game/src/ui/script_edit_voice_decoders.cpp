#include "manotete/game/ui/script_edit_voice_decoders.h"

#include <memory>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
engine::core::background_task_set &
script_edit_voice_decoders::of(script_state &state) {
    if (state.voice_decoders == nullptr) {
        state.voice_decoders =
            std::make_shared<engine::core::background_task_set>();
    }

    return *state.voice_decoders;
}
} // namespace manotete::game::ui::detail
