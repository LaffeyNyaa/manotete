#include "manotete/game/ui/script_edit_stage_flow.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::ui {
namespace {
constexpr float preview_auto_delay =
    static_cast<float>(video::export_line_delay_seconds);

int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}
} // namespace

bool script_edit_stage_flow::flat_line_location(
    const data::script_document &script, std::size_t index,
    script_edit_stage_flow::flat_place &place) {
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

const data::script_line *
script_edit_stage_flow::line_at(const data::script_document &script,
                                std::size_t scene, std::size_t line) {
    if (scene >= script.scenes.size() ||
        line >= script.scenes.at(scene).lines.size()) {
        return nullptr;
    }

    return &script.scenes.at(scene).lines.at(line);
}

void script_edit_stage_flow::sync_preview_target(
    const data::script_document &script, const script_state &state,
    bool preview, script_edit_stage_flow::stage_target &target) {
    if (preview && state.preview_line < state.preview_end) {
        script_edit_stage_flow::flat_place place;

        if (script_edit_stage_flow::flat_line_location(
                script, state.preview_line, place)) {
            target.scene = place.scene;
            target.line_index = place.line;

            target.line = script_edit_stage_flow::line_at(script, place.scene,
                                                          place.line);
        }

        return;
    }

    if (!preview) {
        target.line = script_edit_stage_flow::line_at(script, target.scene,
                                                      target.line_index);
    }
}

void script_edit_stage_flow::begin_stage_fade_if_changed(
    script_state &state, bool preview,
    const script_edit_stage_flow::stage_target &target,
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

void script_edit_stage_flow::advance_export_fade(script_state &state,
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

void script_edit_stage_flow::advance_stage_fade(script_state &state, float dt) {
    const bool fading_in = state.stage_fade.phase == stage_fade_phase::In;

    if (!fading_in && state.stage_fade.phase != stage_fade_phase::Out) {
        return;
    }

    if (state.export_mode) {
        script_edit_stage_flow::advance_export_fade(state, fading_in);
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

void script_edit_stage_flow::commit_shown_stage(
    script_state &state, bool preview,
    const script_edit_stage_flow::stage_target &target,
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

void script_edit_stage_flow::reset_dialogue_scroll(
    frame &frame, script_state &state, bool fade_active,
    const script_edit_stage_flow::stage_target &target) {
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
        engine::ui::widget_key(script_edit::dialogue_scroll_name));
}

void script_edit_stage_flow::advance_preview_typing(
    script_state &state, const script_edit_stage_flow::stage_target &target) {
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

void script_edit_stage_flow::run_preview_flow(
    core::game &game, frame &frame, script_state &state, const data::map *map,
    const script_edit_stage_flow::stage_target &target) {
    if (state.preview_line < state.preview_end &&
        state.played_token != state.preview_line) {
        state.played_token = state.preview_line;

        game.script_ui().start_preview_line(state, map, target.scene,
                                            target.line);
    }

    state.preview_typer.advance(frame.metrics().dt());
    script_edit_stage_flow::advance_preview_typing(state, target);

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
} // namespace manotete::game::ui
