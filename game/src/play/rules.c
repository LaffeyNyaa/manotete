#include "manotete/game/play/rules.h"

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/play/room.h"

bool mano_play_rules_current_scene(const mano_play_room_t *room,
                                   int32_t *out_scene) {
    return mano_play_room_current_scene(room, out_scene);
}

uint32_t mano_play_rules_current_expression(const mano_play_player_t *target) {
    if (target == NULL) {
        return 0U;
    }

    const size_t count = target->character.expressions.count;

    if (count == 0U) {
        return 0U;
    }

    return target->info.expression < (uint32_t)count ? target->info.expression
                                                     : (uint32_t)(count - 1U);
}

const char *mano_play_rules_expression_path(const mano_play_player_t *target,
                                            uint32_t expression) {
    if (target == NULL || target->character.expressions.count == 0U) {
        return NULL;
    }

    const size_t count = target->character.expressions.count;

    if (expression >= count) {
        expression = (uint32_t)(count - 1U);
    }

    return target->character.expressions.items[expression].sprite;
}

bool mano_play_rules_expression_humanoid(const mano_play_player_t *target,
                                         uint32_t expression) {
    if (target == NULL) {
        return false;
    }

    if (target->character.expressions.count == 0U) {
        return target->character.humanoid;
    }

    const size_t count = target->character.expressions.count;

    if (expression >= count) {
        expression = (uint32_t)(count - 1U);
    }

    return !target->character.expressions.items[expression].non_humanoid;
}

float mano_play_rules_standing_x(const mano_play_standing_layout_t *group) {
    if (group == NULL || group->members <= 1U) {
        return 0.5F;
    }

    if (group->members == 2U) {
        return group->slot == 0U ? 0.25F : 0.75F;
    }

    if (group->slot == 0U) {
        return 0.15F;
    }

    return group->slot == 1U ? 0.5F : 0.85F;
}

size_t mano_play_rules_script_actor_slot(
    const mano_play_actor_placement_t *placement) {
    if (placement == NULL) {
        return 0U;
    }

    int position = placement->position;

    if (position < 0) {
        position = 0;
    } else if (position > 2) {
        position = 2;
    }

    if (placement->members >= 3U) {
        if (position == 1) {
            return 0U;
        }

        return position == 2 ? 2U : 1U;
    }

    return position == 2 ? 1U : 0U;
}
