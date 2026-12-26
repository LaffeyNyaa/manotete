#include "manotete/game/play/room_runtime.h"

#include <vector>

namespace manotete::game::play::detail {
/// Carries the animation and character state of an already-known member over
/// to its updated entry, and starts an expression cross-fade when the room
/// switched the expression of a member whose sprite can show it.
/// @param target Destination selected by the current layout or request.
/// @param old_players Read-only std::vector<player> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void room_runtime::copy_runtime(player &target,
                                const std::vector<player> &old_players) {
    for (const player &old : old_players) {
        if (old.info.id != target.info.id) {
            continue;
        }

        target.character = old.character;
        target.alpha = old.alpha;
        target.target_alpha = old.target_alpha;
        target.x = old.x;
        target.target_x = old.target_x;
        target.x_velocity = old.x_velocity;
        target.expression_fade = old.expression_fade;
        target.previous_expression = old.previous_expression;

        if (old.info.expression != target.info.expression &&
            target.character.loaded && !target.character.expressions.empty()) {
            target.previous_expression = old.info.expression;
            target.expression_fade = 0.0F;
        }

        return;
    }
}
} // namespace manotete::game::play::detail
