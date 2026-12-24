#include "manotete/game/ui/script_edit_stage.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage_draw.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::ui::script_edit {
namespace {
struct stage_target;
struct flat_place;

struct script_edit_stage_local {
    static void run_preview_flow(core::game &game, frame &frame,
                                 script_state &state, const data::map *map_data,
                                 const stage_target &stage_target);

    static void begin_stage_fade_if_changed(script_state &state, bool preview,
                                            const stage_target &target,
                                            std::string_view background);

    static void advance_export_fade(script_state &state, bool fading_in);
    static void advance_stage_fade(script_state &state, float dt);

    static void commit_shown_stage(script_state &state, bool preview,
                                   const stage_target &target,
                                   std::string_view background);

    static void reset_dialogue_scroll(frame &frame, script_state &state,
                                      bool fade_active,
                                      const stage_target &target);

    static void advance_preview_typing(script_state &state,
                                       const stage_target &target);

    static void sync_preview_target(const data::script_document &script,
                                    const script_state &state, bool preview,
                                    stage_target &target);

    static bool flat_line_location(const data::script_document &script,
                                   std::size_t index, flat_place &place);
};
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui::script_edit {
namespace {
constexpr float preview_auto_delay =
    static_cast<float>(video::export_line_delay_seconds);

int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}

/// Where a flat preview index lands in the script; a struct so the two out
/// indices cannot be handed to each other's place.
struct flat_place {
    std::size_t scene = 0;
    std::size_t line = 0;
};

/// The flat preview index as a scene and line index, without flattening the
/// whole script every frame.
/// @param script Script document being edited or exported.
/// @param index Zero-based index into the surrounding list.
/// @param place Scene card whose opacity and box are derived.
/// @return True when the operation succeeded; false on refusal or failure.
bool script_edit_stage_local::flat_line_location(
    const data::script_document &script, std::size_t index, flat_place &place) {
    for (std::size_t current = 0; current < script.scenes.size(); ++current) {
        const std::size_t count = script.scenes.at(current).lines.size();

        if (index < count) {
            place.scene = current;
            place.line = index;
            return true;
        }

        index -= count;
    }

    return false;
}

const data::script_line *line_at(const data::script_document &script,
                                 std::size_t scene, std::size_t line) {
    if (scene >= script.scenes.size() ||
        line >= script.scenes.at(scene).lines.size()) {
        return nullptr;
    }

    return &script.scenes.at(scene).lines.at(line);
}

/// What the stage should show this frame: the scene, line and map image.
struct stage_target {
    std::size_t scene = 0;
    std::size_t line_index = 0;
    const data::script_line *line = nullptr;
    const std::string *image = nullptr;
};

/// Moves the target onto the preview cursor while a preview runs.
/// @param script Script document being edited or exported.
/// @param state Read-only state consulted for this frame.
/// @param preview True while showing the preview rather than the committed
/// state.
/// @param target Destination selected by the current layout or request.
void script_edit_stage_local::sync_preview_target(
    const data::script_document &script, const script_state &state,
    bool preview, stage_target &target) {
    if (preview && state.preview_line < state.preview_end) {
        flat_place place;

        if (script_edit_stage_local::flat_line_location(
                script, state.preview_line, place)) {
            target.scene = place.scene;
            target.line_index = place.line;
            target.line = line_at(script, place.scene, place.line);
        }

        return;
    }

    if (!preview) {
        target.line = line_at(script, target.scene, target.line_index);
    }
}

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

/// Starts the cross-fade when the scene or background shown has changed.
/// @param state Mutable state updated during the call.
/// @param preview True while showing the preview rather than the committed
/// state.
/// @param target Destination selected by the current layout or request.
/// @param background Borrowed UTF-8 text; must outlive the call.
void script_edit_stage_local::begin_stage_fade_if_changed(
    script_state &state, bool preview, const stage_target &target,
    std::string_view background) {
    if (state.stage_fade.phase != stage_fade_phase::None) {
        return;
    }

    bool changed = false;

    if (preview) {
        changed = state.preview_shown_scene.has_value() &&
                  target.scene != state.preview_shown_scene.value();
    } else {
        changed =
            state.stage_initialized && (target.scene != state.stage_scene ||
                                        background != state.stage_background);
    }

    if (!changed) {
        return;
    }

    if (preview && state.preview_shown_scene.has_value() &&
        state.preview_shown_line.has_value()) {
        script_edit::script_edit_preview_helpers::start_stage_fade(
            state,
            {
                .scene = state.preview_shown_scene,
                .line = state.preview_shown_line,
            },
            state.stage_background);
    } else {
        script_edit::script_edit_preview_helpers::start_stage_fade(
            state, {.scene = state.stage_scene, .line = state.stage_line},
            state.stage_background);
    }
}

/// Walks the fade in export frames instead of wall time.
/// @param state Mutable state updated during the call.
/// @param fading_in True to enable fading in; false to leave it off.
void script_edit_stage_local::advance_export_fade(script_state &state,
                                                  bool fading_in) {
    const int limit = pacing_frames(
        static_cast<double>(play::stage_motion::scene_fade_seconds),
        state.export_frame_rate);

    ++state.stage_fade.frames;

    const float progress =
        static_cast<float>(state.stage_fade.frames) / static_cast<float>(limit);

    if (fading_in) {
        state.stage_fade.alpha = std::min(1.0F, progress);

        if (state.stage_fade.frames >= limit) {
            state.stage_fade.alpha = 1.0F;
            state.stage_fade.phase = stage_fade_phase::Out;
            state.stage_fade.frames = 0;
        }

        return;
    }

    state.stage_fade.alpha = std::max(0.0F, 1.0F - progress);

    if (state.stage_fade.frames >= limit) {
        state.stage_fade.alpha = 0.0F;
        state.stage_fade.phase = stage_fade_phase::None;
        state.stage_fade.frames = 0;
    }
}

/// Advances the stage cross-fade one frame.
/// @param state Mutable state updated during the call.
/// @param dt Elapsed frame time in seconds.
void script_edit_stage_local::advance_stage_fade(script_state &state,
                                                 float dt) {
    const bool fading_in = state.stage_fade.phase == stage_fade_phase::In;

    if (!fading_in && state.stage_fade.phase != stage_fade_phase::Out) {
        return;
    }

    if (state.export_mode) {
        script_edit_stage_local::advance_export_fade(state, fading_in);
        return;
    }

    if (fading_in) {
        state.stage_fade.alpha += dt / play::stage_motion::scene_fade_seconds;

        if (state.stage_fade.alpha >= 1.0F) {
            state.stage_fade.alpha = 1.0F;
            state.stage_fade.phase = stage_fade_phase::Out;
        }

        return;
    }

    state.stage_fade.alpha -= dt / play::stage_motion::scene_fade_seconds;

    if (state.stage_fade.alpha <= 0.0F) {
        state.stage_fade.alpha = 0.0F;
        state.stage_fade.phase = stage_fade_phase::None;
    }
}

/// @param state Mutable state updated during the call.
/// @param preview True while showing the preview rather than the committed
/// state.
/// @param target Destination selected by the current layout or request.
/// @param background Borrowed UTF-8 text; must outlive the call.
void script_edit_stage_local::commit_shown_stage(script_state &state,
                                                 bool preview,
                                                 const stage_target &target,
                                                 std::string_view background) {
    if (preview) {
        state.preview_shown_scene = target.scene;
        state.preview_shown_line = target.line_index;
    } else {
        state.stage_scene = target.scene;
        state.stage_line = target.line_index;
    }

    state.stage_background.assign(background);
    state.stage_initialized = true;
}

/// A new dialogue line restarts the scroll of its box.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param fade_active True to enable fade active; false to leave it off.
/// @param target Destination selected by the current layout or request.
void script_edit_stage_local::reset_dialogue_scroll(
    frame &frame, script_state &state, bool fade_active,
    const stage_target &target) {
    if (fade_active) {
        return;
    }

    if (state.dialogue_scroll_scene == target.scene &&
        state.dialogue_scroll_line == target.line_index) {
        return;
    }

    state.dialogue_scroll_scene = target.scene;
    state.dialogue_scroll_line = target.line_index;

    frame.scrolling().scroll_reset(
        engine::ui::widget_key(dialogue_scroll_name));
}

/// In export the typewriter runs on a frame budget instead of time.
/// @param state Mutable state updated during the call.
/// @param target Destination selected by the current layout or request.
void script_edit_stage_local::advance_preview_typing(
    script_state &state, const stage_target &target) {
    if (!state.export_mode) {
        return;
    }

    ++state.preview_typer_frames;

    const int characters =
        target.line == nullptr
            ? 0
            : static_cast<int>(engine::core::utf8_count(target.line->text));

    const int typing_frames =
        std::max(1, static_cast<int>(std::ceil(static_cast<double>(characters) *
                                               state.export_frame_rate /
                                               video::export_typing_speed)));

    if (state.preview_typer_frames >= typing_frames) {
        state.preview_typer.finish();
    }
}

/// Drives the auto-advance of the script preview once it may run.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param map Map entity read or compared during the call.
/// @param target Destination selected by the current layout or request.
void script_edit_stage_local::run_preview_flow(core::game &game, frame &frame,
                                               script_state &state,
                                               const data::map *map,
                                               const stage_target &target) {
    if (state.preview_line < state.preview_end &&
        state.played_token != state.preview_line) {
        state.played_token = state.preview_line;

        game.script_ui().start_preview_line(state, map, target.scene,
                                            target.line);
    }

    state.preview_typer.advance(frame.metrics().dt());
    script_edit_stage_local::advance_preview_typing(state, target);

    if (state.voice_mode == voice_preview_mode::Line) {
        if (state.voice_pending || !state.voice_finished ||
            !state.preview_typer.complete()) {
            return;
        }

        game.script_ui().advance_script_preview();

        return;
    }

    if (!state.preview_typer.complete()) {
        state.preview_timer = 0.0F;
        return;
    }

    if (state.export_mode) {
        ++state.preview_delay_frames;

        if (state.preview_delay_frames >=
            pacing_frames(preview_auto_delay, state.export_frame_rate)) {
            game.script_ui().advance_script_preview();
        }

        return;
    }

    state.preview_timer += frame.metrics().dt();

    if (state.preview_timer >= preview_auto_delay) {
        game.script_ui().advance_script_preview();
    }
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

    script_edit_stage_local::sync_preview_target(*script, state, preview,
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

    script_edit_stage_local::begin_stage_fade_if_changed(state, preview, target,
                                                         target_background);

    const bool was_fading_in = state.stage_fade.phase == stage_fade_phase::In;

    script_edit_stage_local::advance_stage_fade(state, frame.metrics().dt());

    if (was_fading_in && state.stage_fade.phase == stage_fade_phase::Out) {
        script_edit_stage_local::commit_shown_stage(state, preview, target,
                                                    target_background);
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

    script_edit_stage_local::sync_preview_target(*script, state, preview,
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
                        ? line_at(*script, *fade_scene, *fade_line)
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

    script_edit_stage_local::reset_dialogue_scroll(frame, state, fade_active,
                                                   target);

    game.script_ui().draw_script_dialogue(
        frame, fade_active ? &empty_line : target.line,
        preview && !fade_active ? &state.preview_typer : nullptr);

    if (!fade_active) {
        script_edit_stage_local::commit_shown_stage(state, preview, target,
                                                    target_background);
    }

    if (!preview || fade_active || state.black.blocking()) {
        return;
    }

    script_edit_stage_local::run_preview_flow(game, frame, state, map, target);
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

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
