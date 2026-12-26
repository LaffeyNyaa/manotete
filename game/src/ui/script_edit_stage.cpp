#include "manotete/game/ui/script_edit_stage.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_stage_draw.h"
#include "manotete/game/ui/script_edit_stage_flow.h"
#include "manotete/game/ui/script_edit_stage_internal_types.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
/// The map scene image the target resolves to, if the map has one.
/// @param map Map entity read or compared during the call.
/// @param script Script document being edited or exported.
/// @param scene Scene identifier selecting the displayed scene.
/// @return Borrowed result, or nullptr when none is available.
const std::string *target_image(const data::map *map,
                                const data::script_document &script,
                                std::size_t scene) {
    if (scene >= script.scenes.size()) {
        return nullptr;
    }

    const data::script_scene_entry &entry = script.scenes.at(scene);

    if (map == nullptr || !entry.map_scene.has_value() ||
        static_cast<std::size_t>(*entry.map_scene) >= map->scenes.size()) {
        return nullptr;
    }

    return &map->scenes.at(static_cast<std::size_t>(*entry.map_scene)).image;
}

/// Stands in for the dialogue during a scene fade, so the box keeps its shape
/// on the mask instead of vanishing with the stage.
const data::script_line empty_line{};
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::sync_stage_preview(core::game &game, frame &frame,
                                                script_state &state) {
    using namespace manotete::game::ui::script_edit;

    data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return;
    }

    game.script_ui().update_voice_preview(state, frame.metrics().dt());
    game.script_ui().update_preview_black(state, frame.metrics().dt());

    const data::map *map = game.script_ui().bound_map();
    const bool preview = state.preview_active;

    stage_target target{
        .scene = state.scene_index,
        .line_index = state.line_index,
    };

    detail::script_edit_stage_flow::sync_preview_target(*script, state, preview,
                                                        target);

    target.image = target_image(map, *script, target.scene);

    const std::string target_background =
        target.image != nullptr ? *target.image : std::string();

    if (preview && state.preview_typer_line != state.preview_line) {
        state.preview_typer_line = state.preview_line;
        state.preview_typer_frames = 0;
        state.preview_delay_frames = 0;
        state.preview_voice_frames = 0;

        state.preview_typer.reset(
            target.line != nullptr ? engine::core::utf8_count(target.line->text)
                                   : 0);
    }

    detail::script_edit_stage_flow::begin_stage_fade_if_changed(
        state, preview, target, target_background);

    const bool was_fading_in = state.stage_fade.phase == stage_fade_phase::In;

    detail::script_edit_stage_flow::advance_stage_fade(state,
                                                       frame.metrics().dt());

    if (was_fading_in && state.stage_fade.phase == stage_fade_phase::Out) {
        detail::script_edit_stage_flow::commit_shown_stage(
            state, preview, target, target_background);
    }
}

void ui::script_editor_host::draw_stage_layers(core::game &game, frame &frame,
                                               script_state &state) {
    using namespace manotete::game::ui::script_edit;

    data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return;
    }

    const data::map *map = game.script_ui().bound_map();
    const bool preview = state.preview_active;

    stage_target target{
        .scene = state.scene_index,
        .line_index = state.line_index,
    };

    detail::script_edit_stage_flow::sync_preview_target(*script, state, preview,
                                                        target);

    target.image = target_image(map, *script, target.scene);

    const std::string target_background =
        target.image != nullptr ? *target.image : std::string();

    const bool fade_active = state.stage_fade.phase != stage_fade_phase::None;

    const data::script_line *draw_line = target.line;
    const std::string *draw_image = target.image;

    if (state.stage_fade.phase == stage_fade_phase::In) {
        const auto fade_scene = state.stage_fade.scene;
        const auto fade_line = state.stage_fade.line;

        draw_line = fade_scene.has_value() && fade_line.has_value()
                        ? detail::script_edit_stage_flow::line_at(
                              *script, *fade_scene, *fade_line)
                        : nullptr;

        draw_image = &state.stage_fade.background;
    }

    game.script_ui().draw_stage_background(frame, state, draw_image);

    const float sprite_opacity =
        fade_active ? 1.0F - state.stage_fade.alpha : 1.0F;

    game.script_ui().draw_stage_sprites(frame, state, draw_line,
                                        sprite_opacity);

    if (fade_active && state.stage_fade.alpha > 0.0F) {
        const engine::ui::rect screen{
            .x = 0.0F,
            .y = 0.0F,
            .w = static_cast<float>(frame.metrics().dp_width()),
            .h = static_cast<float>(frame.metrics().dp_height()),
        };

        frame.surfaces().draw().fill(
            screen,
            engine::ui::color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(
                    std::clamp(state.stage_fade.alpha, 0.0F, 1.0F) * 255.0F),
            });
    }

    detail::script_edit_stage_flow::reset_dialogue_scroll(frame, state,
                                                          fade_active, target);

    game.script_ui().draw_script_dialogue(
        frame, fade_active ? &empty_line : target.line,
        preview && !fade_active ? &state.preview_typer : nullptr);

    if (!fade_active) {
        detail::script_edit_stage_flow::commit_shown_stage(
            state, preview, target, target_background);
    }

    if (!preview || fade_active || state.black.blocking()) {
        return;
    }

    detail::script_edit_stage_flow::run_preview_flow(game, frame, state, map,
                                                     target);
}

void ui::script_editor_host::draw_script_edit_stage() const {
    core::game &game = owner();

    if (game.script_view() == nullptr) {
        return;
    }

    frame &frame = game.ui()->frame();
    script_state &state = *game.script_view();

    sync_stage_preview(game, frame, state);
    draw_stage_layers(game, frame, state);
}
} // namespace manotete::game::ui
