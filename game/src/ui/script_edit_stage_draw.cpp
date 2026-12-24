#include "manotete/game/ui/script_edit_stage_draw.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
struct stage_target;

struct script_edit_stage_draw_local {
    static std::vector<stage_target>
    collect_stage_targets(core::game &game, script_state &state,
                          const data::script_line *line);

    static void
    reconcile_stage_actors(std::vector<script_stage_actor> &actors,
                           const std::vector<stage_target> &targets);

    static void advance_stage_actors(std::vector<script_stage_actor> &actors,
                                     float dt);
};
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui::script_edit {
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

struct stage_target {
    std::string character_id;
    std::size_t slot = 0;
    texture_id texture = texture_none;
    int width = 0;
    int height = 0;
    float center = 0.5F;
    bool humanoid = true;
    bool resolved = false;
};

/// An actor with no character, or one whose character has no expressions,
/// contributes no target, so its sprite fades out.
/// @param game Game services supplying state, settings and engine handles.
/// @param state Mutable state updated during the call.
/// @param line Zero-based line index.
/// @return The resulting collection, empty when there is nothing to report.
/// @throws std::bad_alloc when allocating, formatting or logging.
std::vector<stage_target> script_edit_stage_draw_local::collect_stage_targets(
    core::game &game, script_state &state, const data::script_line *line) {
    std::vector<stage_target> targets;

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

        stage_target target;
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

        auto found =
            std::ranges::find_if(targets, [&target](const stage_target &item) {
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
/// @param actors Number of speaker cards on the line.
/// @param targets Read-only std::vector<stage_target> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void script_edit_stage_draw_local::reconcile_stage_actors(
    std::vector<script_stage_actor> &actors,
    const std::vector<stage_target> &targets) {
    for (const stage_target &target : targets) {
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
        const bool present =
            std::ranges::any_of(targets, [&actor](const stage_target &item) {
                return item.slot == actor.slot;
            });

        if (!present) {
            actor.target_alpha = 0.0F;
        }
    }
}

void script_edit_stage_draw_local::advance_stage_actors(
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
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_stage_background(engine::ui::frame &frame,
                                               script_state &state,
                                               const std::string *path) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (path == nullptr || path->empty()) {
        state.background_src.clear();
        state.background_texture = texture_none;
        state.background_width = 0;
        state.background_height = 0;

        return;
    }

    if (state.background_src != *path) {
        state.background_src = *path;
        state.background_texture = texture_none;
        state.background_width = 0;
        state.background_height = 0;
    }

    stage_image image{
        .texture = state.background_texture,
        .width = static_cast<float>(state.background_width),
        .height = static_cast<float>(state.background_height),
    };

    if (!game.editors_ui().resolve_editor_stage_image(state.background_src,
                                                      image)) {
        state.background_texture = texture_none;
        state.background_width = 0;
        state.background_height = 0;

        return;
    }

    state.background_texture = image.texture;
    state.background_width = static_cast<int>(image.width);
    state.background_height = static_cast<int>(image.height);

    stage_sprite_layout_helpers::draw_stage_background(
        &frame.surfaces().draw(), frame.metrics().viewport(), image);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_stage_sprites(engine::ui::frame &frame,
                                            script_state &state,
                                            const data::script_line *line,
                                            float opacity) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    const std::vector<stage_target> targets =
        script_edit_stage_draw_local::collect_stage_targets(game, state, line);

    script_edit_stage_draw_local::reconcile_stage_actors(state.stage_actors,
                                                         targets);

    script_edit_stage_draw_local::advance_stage_actors(state.stage_actors,
                                                       frame.metrics().dt());

    for (const script_stage_actor &actor : state.stage_actors) {
        const stage_image current{
            .texture = actor.texture,
            .width = static_cast<float>(actor.width),
            .height = static_cast<float>(actor.height),
        };

        const bool has_previous =
            actor.previous_texture.has_value() && actor.expression_fade < 1.0F;

        const stage_image previous{
            .texture =
                has_previous ? actor.previous_texture.value() : texture_none,
            .width = static_cast<float>(actor.previous_width),
            .height = static_cast<float>(actor.previous_height),
        };

        // One command blends the two images pixel by pixel, so the outgoing
        // sprite never dims the scene through the character and a swap of
        // characters dissolves instead of leaving both frames visible at once.
        stage_sprite_layout_helpers::stage_sprite_change(
            &frame.surfaces().draw(), frame.metrics().viewport(),
            make_sprite_pair({
                .previous = has_previous ? &previous : nullptr,
                .current = &current,
                .paint =
                    {
                        .center_x = actor.x,
                        .opacity = actor.alpha * opacity,
                    },
                .previous_humanoid = actor.previous_humanoid,
                .current_humanoid = actor.humanoid,
                .fade = actor.expression_fade,
            }));
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
