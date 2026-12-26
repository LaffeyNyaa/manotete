#include "manotete/game/ui/script_edit_stage_draw.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_stage_draw_internal_types.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_stage_actor_sync.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void script_editor_host::draw_stage_background(engine::ui::frame &frame,
                                               script_state &state,
                                               const std::string *path) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    using engine::gpu::texture_none;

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

void script_editor_host::draw_stage_sprites(engine::ui::frame &frame,
                                            script_state &state,
                                            const data::script_line *line,
                                            float opacity) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    using engine::gpu::texture_none;

    const std::vector<stage_draw_target> targets =
        detail::script_stage_actor_sync::collect_stage_targets(game, state,
                                                               line);

    detail::script_stage_actor_sync::reconcile_stage_actors(state.stage_actors,
                                                            targets);

    detail::script_stage_actor_sync::advance_stage_actors(state.stage_actors,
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
