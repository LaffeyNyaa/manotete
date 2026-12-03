#include "mano/game/ui/script_edit_stage_draw.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/editor/editor.h"
#include "mano/game/play/rules.h"
#include "mano/game/play/stage_motion.h"
#include "mano/game/ui/script_edit_document.h"
#include "mano/game/ui/stage_sprite_layout.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

namespace {

using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::image_style;
using engine::ui::rect;

constexpr engine::ui::color sprite_tint{255, 255, 255, 255};

/** A missing expression falls back to the character's first one, so a renamed
    sprite never blanks the stage. */
const data::expression *find_expression(const data::character &character,
                                        const data::script_actor &actor) {
    for (const data::expression &item : character.expressions) {
        if (item.name == actor.expression) {
            return &item;
        }
    }

    return character.expressions.empty() ? nullptr
                                         : &character.expressions.front();
}

texture_id resolve(core::state &game, const std::string &path) {
    if (path.empty()) {
        return texture_none;
    }

    return editor::resolve_texture(game, path.c_str());
}

struct stage_target {
    std::string character_id;
    std::size_t slot = 0;
    texture_id texture = texture_none;
    int width = 0;
    int height = 0;
    float center = 0.5f;
    bool humanoid = true;
    bool resolved = false;
};

/** A two-actor line has no center slot, so a stored center reads as its left
    side. */
std::size_t direction_slot(std::size_t members, int position) {
    position = std::clamp(position, 0, 2);

    if (members >= 3) {
        return position == 1 ? 0 : (position == 2 ? 2 : 1);
    }

    return position == 2 ? 1 : 0;
}

/** An actor with no character, or one whose character has no expressions,
    contributes no target, so its sprite fades out. */
std::vector<stage_target> collect_stage_targets(core::state &game,
                                                script_state &state,
                                                const data::script_line *line) {
    std::vector<stage_target> targets;

    if (line == nullptr) {
        return targets;
    }

    targets.reserve(line->actors.size());

    const std::size_t members = line->actors.size();

    for (std::size_t index = 0; index < line->actors.size(); ++index) {
        const data::script_actor &actor = line->actors[index];

        const data::character *character =
            character_by_id(game, actor.character_id);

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
        target.humanoid = character->humanoid;

        target.center =
            play::standing_x(members, direction_slot(members, actor.position));

        const texture_id texture = resolve(game, expression->sprite);

        if (texture != texture_none) {
            std::pair<int, int> &size = state.preview_sprite_sizes[texture];

            if (size.second <= 0) {
                size = game.gpu->texture_size(texture);
            }

            if (size.second > 0) {
                target.texture = texture;
                target.width = size.first;
                target.height = size.second;
                target.resolved = true;
            }
        }

        auto found = std::find_if(targets.begin(), targets.end(),
                                  [&target](const stage_target &item) {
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

/** A changed texture keeps the old image for a cross-fade, held fully opaque
    only when it is another expression of the same character, and a newcomer
    starts transparent on its target. */
void reconcile_stage_actors(std::vector<script_stage_actor> &actors,
                            const std::vector<stage_target> &targets) {
    for (const stage_target &target : targets) {
        auto found = std::find_if(actors.begin(), actors.end(),
                                  [&target](const script_stage_actor &item) {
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
            item.alpha = 0.0f;
            item.target_alpha = 1.0f;
            item.x = target.center;
            item.target_x = target.center;
            item.x_velocity = 0.0f;
            item.expression_fade = 1.0f;
            item.previous_valid = false;

            actors.push_back(std::move(item));

            continue;
        }

        if (target.resolved && found->texture != target.texture) {
            found->previous_texture = found->texture;
            found->previous_width = found->width;
            found->previous_height = found->height;
            found->previous_humanoid = found->humanoid;
            found->previous_valid = true;

            found->previous_same_character =
                found->character_id == target.character_id;

            found->expression_fade = 0.0f;

            found->texture = target.texture;
            found->width = target.width;
            found->height = target.height;
            found->humanoid = target.humanoid;
            found->character_id = target.character_id;
        } else if (target.resolved) {
            found->character_id = target.character_id;
            found->humanoid = target.humanoid;
        }

        if (found->alpha <= 0.05f) {
            found->x = target.center;
            found->x_velocity = 0.0f;
        }

        found->target_x = target.center;
        found->target_alpha = 1.0f;
    }

    for (script_stage_actor &actor : actors) {
        const bool present = std::any_of(targets.begin(), targets.end(),
                                         [&actor](const stage_target &item) {
                                             return item.slot == actor.slot;
                                         });

        if (!present) {
            actor.target_alpha = 0.0f;
        }
    }
}

void advance_stage_actors(std::vector<script_stage_actor> &actors, float dt) {
    for (script_stage_actor &actor : actors) {
        const float alpha_step = dt * play::stage_motion::sprite_fade_rate;

        if (actor.alpha < actor.target_alpha) {
            actor.alpha =
                std::min(actor.target_alpha, actor.alpha + alpha_step);
        } else if (actor.alpha > actor.target_alpha) {
            actor.alpha =
                std::max(actor.target_alpha, actor.alpha - alpha_step);
        }

        constexpr float omega = play::stage_motion::sprite_slide_omega;

        const float offset = actor.x - actor.target_x;
        const float decay = std::exp(-omega * dt);

        const float impulse = (actor.x_velocity + omega * offset) * dt;

        actor.x = actor.target_x + (offset + impulse) * decay;
        actor.x_velocity = (actor.x_velocity - omega * impulse) * decay;

        if (std::fabs(actor.x - actor.target_x) < 0.0005f &&
            std::fabs(actor.x_velocity) < 0.005f) {
            actor.x = actor.target_x;
            actor.x_velocity = 0.0f;
        }

        if (actor.previous_valid) {
            actor.expression_fade +=
                dt * play::stage_motion::sprite_expression_fade_rate;

            if (actor.expression_fade >= 1.0f) {
                actor.expression_fade = 1.0f;
                actor.previous_valid = false;
            }
        }
    }

    std::erase_if(actors, [](const script_stage_actor &actor) {
        return actor.target_alpha <= 0.0f &&
               actor.alpha <= play::stage_motion::sprite_minimum_opacity;
    });
}

void draw_stage_sprite(engine::ui::frame_state &frame, texture_id texture,
                       int texture_width, int texture_height, float center,
                       float opacity, bool humanoid) {
    if (texture_width <= 0 || texture_height <= 0) {
        return;
    }

    const float aspect =
        static_cast<float>(texture_width) / static_cast<float>(texture_height);

    const rect box = stage_sprite_box(frame.viewport, center, aspect, humanoid);

    image_style style;
    style.tint = sprite_tint.scaled_alpha(opacity);
    style.cover = false;

    frame.draw->image(texture, box, style, 0.0f);
}

} // namespace

void draw_stage_background(core::state &game, engine::ui::frame_state &frame,
                           script_state &state, const std::string *path) {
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

    const texture_id texture = resolve(game, *path);

    if (texture == texture_none) {
        state.background_texture = texture_none;
        state.background_width = 0;
        state.background_height = 0;

        return;
    }

    if (texture != state.background_texture) {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        if (size.first <= 0 || size.second <= 0) {
            state.background_texture = texture_none;
            state.background_width = 0;
            state.background_height = 0;

            return;
        }

        state.background_texture = texture;
        state.background_width = size.first;
        state.background_height = size.second;
    }

    if (state.background_width <= 0 || state.background_height <= 0) {
        return;
    }

    image_style style;
    style.cover = true;

    frame.draw->image(texture, frame.viewport, style,
                      static_cast<float>(state.background_width) /
                          static_cast<float>(state.background_height));
}

void draw_stage_sprites(core::state &game, engine::ui::frame_state &frame,
                        script_state &state, const data::script_line *line,
                        float opacity) {
    const std::vector<stage_target> targets =
        collect_stage_targets(game, state, line);

    reconcile_stage_actors(state.stage_actors, targets);
    advance_stage_actors(state.stage_actors, frame.dt);

    for (const script_stage_actor &actor : state.stage_actors) {
        const bool current_ready = actor.texture != texture_none &&
                                   actor.width > 0 && actor.height > 0;

        const bool has_previous =
            actor.previous_valid && actor.expression_fade < 1.0f;

        const float current_opacity =
            (has_previous ? actor.alpha * actor.expression_fade : actor.alpha) *
            opacity;

        const bool show_current =
            current_ready &&
            current_opacity > play::stage_motion::sprite_minimum_opacity;

        if (has_previous) {
            const bool previous_ready =
                actor.previous_texture != texture_none &&
                actor.previous_width > 0 && actor.previous_height > 0;

            const float previous_opacity =
                actor.alpha *
                (actor.previous_same_character || !show_current
                     ? 1.0f
                     : 1.0f - actor.expression_fade) *
                opacity;

            if (previous_ready &&
                previous_opacity > play::stage_motion::sprite_minimum_opacity) {
                draw_stage_sprite(frame, actor.previous_texture,
                                  actor.previous_width, actor.previous_height,
                                  actor.x, previous_opacity,
                                  actor.previous_humanoid);
            }
        }

        if (show_current) {
            draw_stage_sprite(frame, actor.texture, actor.width, actor.height,
                              actor.x, current_opacity, actor.humanoid);
        }
    }
}

} // namespace mano::game::ui::script_edit
