#include "manotete/game/ui/script_stage_actor_sync.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::core::anim;
using engine::gpu::texture_id;
using engine::gpu::texture_none;

/// A missing expression falls back to the character's first one, so a renamed
/// sprite never blanks the stage.
/// @param character Read-only data::character borrowed for the call.
/// @param actor Read-only data::script_actor borrowed for the call.
/// @return Borrowed result, or nullptr when none is available.
const data::expression *find_expression(const data::character &character,
                                        const data::script_actor &actor) {
    const auto found = std::ranges::find_if(
        character.expressions, [&actor](const data::expression &item) {
            return item.name == actor.expression;
        });

    if (found != std::ranges::end(character.expressions)) {
        return &*found;
    }

    return character.expressions.empty() ? nullptr
                                         : &character.expressions.front();
}
} // namespace

/// An actor with no character, or one whose character has no expressions,
/// contributes no target, so its sprite fades out.
std::vector<script_stage_actor_sync::stage_draw_target>
script_stage_actor_sync::collect_stage_targets(core::game &game,
                                               script_state &state,
                                               const data::script_line *line) {
    std::vector<script_stage_actor_sync::stage_draw_target> targets;

    if (line == nullptr) {
        return targets;
    }

    targets.reserve(line->actors.size());

    const std::size_t members = line->actors.size();

    for (std::size_t index = 0; index < line->actors.size(); ++index) {
        const data::script_actor &actor = line->actors.at(index);

        const data::character *character =
            game.script_ui().character_by_id(actor.character_id);

        if (character == nullptr) {
            continue;
        }

        const data::expression *expression = find_expression(*character, actor);

        if (expression == nullptr) {
            continue;
        }

        script_stage_actor_sync::stage_draw_target target;
        target.character_id = actor.character_id;
        target.slot = index;
        target.humanoid = !expression->non_humanoid;

        target.center = play::standing_x({
            .members = members,
            .slot = play::script_actor_slot(
                {.members = members, .position = actor.position}),
        });

        const texture_id texture =
            expression->sprite.empty()
                ? texture_none
                : game.resolve_texture(expression->sprite);

        if (texture != texture_none) {
            std::pair<int, int> &size = state.preview_sprite_sizes[texture];

            if (size.second <= 0) {
                size = game.gpu()->texture_size(texture);
            }

            if (size.second > 0) {
                target.texture = texture;
                target.width = size.first;
                target.height = size.second;
                target.resolved = true;
            }
        }

        auto found = std::ranges::find_if(
            targets,
            [&target](const script_stage_actor_sync::stage_draw_target &item) {
                return item.slot == target.slot;
            });

        if (found != targets.end()) {
            *found = target;
        } else {
            targets.push_back(std::move(target));
        }
    }

    return targets;
}

/// A changed texture keeps the old image for the pixel cross-fade, and a
/// newcomer starts transparent on its target.
void script_stage_actor_sync::reconcile_stage_actors(
    std::vector<script_stage_actor> &actors,
    const std::vector<script_stage_actor_sync::stage_draw_target> &targets) {
    for (const script_stage_actor_sync::stage_draw_target &target : targets) {
        auto found = std::ranges::find_if(
            actors, [&target](const script_stage_actor &item) {
                return item.slot == target.slot;
            });

        if (found == actors.end()) {
            if (!target.resolved) {
                continue;
            }

            script_stage_actor item;
            item.character_id = target.character_id;
            item.slot = target.slot;
            item.texture = target.texture;
            item.width = target.width;
            item.height = target.height;
            item.humanoid = target.humanoid;
            item.alpha = 0.0F;
            item.target_alpha = 1.0F;
            item.x = target.center;
            item.target_x = target.center;
            item.x_velocity = 0.0F;
            item.expression_fade = 1.0F;

            actors.push_back(std::move(item));

            continue;
        }

        if (target.resolved && found->texture != target.texture) {
            found->previous_texture = found->texture;
            found->previous_width = found->width;
            found->previous_height = found->height;
            found->previous_humanoid = found->humanoid;

            found->expression_fade = 0.0F;

            found->texture = target.texture;
            found->width = target.width;
            found->height = target.height;
            found->humanoid = target.humanoid;
            found->character_id = target.character_id;
        } else if (target.resolved) {
            found->character_id = target.character_id;
            found->humanoid = target.humanoid;
        }

        if (found->alpha <= 0.05F) {
            found->x = target.center;
            found->x_velocity = 0.0F;
        }

        found->target_x = target.center;
        found->target_alpha = 1.0F;
    }

    for (script_stage_actor &actor : actors) {
        const bool present = std::ranges::any_of(
            targets,
            [&actor](const script_stage_actor_sync::stage_draw_target &item) {
                return item.slot == actor.slot;
            });

        if (!present) {
            actor.target_alpha = 0.0F;
        }
    }
}

void script_stage_actor_sync::advance_stage_actors(
    std::vector<script_stage_actor> &actors, float dt) {
    for (script_stage_actor &actor : actors) {
        const float alpha_step = dt * play::stage_motion::sprite_fade_rate;

        if (actor.alpha < actor.target_alpha) {
            actor.alpha =
                std::min(actor.target_alpha, actor.alpha + alpha_step);
        } else if (actor.alpha > actor.target_alpha) {
            actor.alpha =
                std::max(actor.target_alpha, actor.alpha - alpha_step);
        }

        actor.x = anim::spring_step(
            actor.x, actor.x_velocity, actor.target_x,
            {
                .delta_time = dt,
                .omega = play::stage_motion::sprite_slide_omega,
            });

        if (actor.previous_texture.has_value()) {
            actor.expression_fade +=
                dt * play::stage_motion::sprite_expression_fade_rate;

            if (actor.expression_fade >= 1.0F) {
                actor.expression_fade = 1.0F;
                actor.previous_texture.reset();
            }
        }
    }

    std::erase_if(actors, [](const script_stage_actor &actor) {
        return actor.target_alpha <= 0.0F &&
               actor.alpha <= play::stage_motion::sprite_minimum_opacity;
    });
}
} // namespace manotete::game::ui
