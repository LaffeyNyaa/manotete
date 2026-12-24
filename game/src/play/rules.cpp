#include "manotete/game/play/rules.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::play {
std::optional<std::int32_t> current_scene(const room &target) {
    return target.current_scene();
}

std::uint32_t current_expression(const player &target) {
    const std::size_t count = target.character.expressions.size();

    if (count == 0) {
        return 0;
    }

    return target.info.expression < static_cast<std::uint32_t>(count)
               ? target.info.expression
               : static_cast<std::uint32_t>(count - 1);
}

const std::string &expression_path(const player &target,
                                   std::uint32_t expression_data) {
    if (target.character.expressions.empty()) {
        static const std::string none;
        return none;
    }

    const std::size_t count = target.character.expressions.size();

    if (expression_data >= count) {
        expression_data = static_cast<std::uint32_t>(count - 1);
    }

    return target.character.expressions.at(expression_data).path;
}

bool expression_humanoid(const player &target, std::uint32_t expression_data) {
    if (target.character.expressions.empty()) {
        return target.character.humanoid;
    }

    const std::size_t count = target.character.expressions.size();

    if (expression_data >= count) {
        expression_data = static_cast<std::uint32_t>(count - 1);
    }

    return !target.character.expressions.at(expression_data).non_humanoid;
}

float standing_x(const standing_layout &group) {
    if (group.members <= 1) {
        return 0.5F;
    }

    if (group.members == 2) {
        return group.slot == 0 ? 0.25F : 0.75F;
    }

    if (group.slot == 0) {
        return 0.15F;
    }

    return group.slot == 1 ? 0.5F : 0.85F;
}

std::size_t script_actor_slot(const actor_placement &placement) {
    const int position = std::clamp(placement.position, 0, 2);

    if (placement.members >= 3) {
        if (position == 1) {
            return 0;
        }

        return position == 2 ? 2 : 1;
    }

    return position == 2 ? 1 : 0;
}
} // namespace manotete::game::play

namespace manotete::game::core {
bool game::close_play_layers() {
    if (play::driver *driver = active_play_driver(); driver != nullptr) {
        driver->stop_history_voice();
    }

    ui::play_view *view = play_view();
    return view != nullptr && view->close_layers();
}

void game::reset_play() {
    if (play::driver *driver = active_play_driver(); driver != nullptr) {
        driver->stop_history_voice();
    }

    set_play_view(nullptr);
}
} // namespace manotete::game::core
