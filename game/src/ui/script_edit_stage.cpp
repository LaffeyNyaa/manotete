#include "manotete/game/ui/script_edit_stage.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage_draw.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr float preview_auto_delay =
    static_cast<float>(video::export_line_delay_seconds);

int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}

/** Where a flat preview index lands in the script; a struct so the two out
    indices cannot be handed to each other's place. */
struct flat_place {
    std::size_t scene = 0;
    std::size_t line = 0;
};

/** The flat preview index as a scene and line index, without flattening the
    whole script every frame. */
bool flat_line_location(const data::script_document &script, std::size_t index,
                        flat_place &place) {
    for (std::size_t current = 0; current < script.scenes.size(); ++current) {
        const std::size_t count = script.scenes[current].lines.size();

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
        line >= script.scenes[scene].lines.size()) {
        return nullptr;
    }

    return &script.scenes[scene].lines[line];
}

/** Stands in for the dialogue during a scene fade, so the box keeps its shape
    on the mask instead of vanishing with the stage. */
const data::script_line empty_line{};
} // namespace

void draw_script_edit_stage(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    frame_state &frame = game.ui->frame();
    script_state &state = *game.script_view;
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    update_voice_preview(game, state, frame.dt);
    update_preview_black(game, state, frame.dt);

    const data::map *map = bound_map(game);
    const bool preview = state.preview_active;

    std::size_t target_scene = state.scene_index;
    std::size_t target_line_index = state.line_index;
    const data::script_line *target_line = nullptr;

    if (preview && state.preview_line < state.preview_end) {
        flat_place place;

        if (flat_line_location(*script, state.preview_line, place)) {
            target_scene = place.scene;
            target_line_index = place.line;
            target_line = line_at(*script, place.scene, place.line);
        }
    } else if (!preview) {
        target_line = line_at(*script, target_scene, target_line_index);
    }

    const data::script_scene_entry *target_scene_entry =
        target_scene < script->scenes.size() ? &script->scenes[target_scene]
                                             : nullptr;

    const std::string *target_image = nullptr;

    if (target_scene_entry != nullptr && map != nullptr &&
        target_scene_entry->map_scene >= 0 &&
        static_cast<std::size_t>(target_scene_entry->map_scene) <
            map->scenes.size()) {
        target_image = &map->scenes[static_cast<std::size_t>(
                                        target_scene_entry->map_scene)]
                            .image;
    }

    const std::string target_background =
        target_image != nullptr ? *target_image : std::string();

    if (preview && state.preview_typer_line != state.preview_line) {
        state.preview_typer_line = state.preview_line;
        state.preview_typer_frames = 0;
        state.preview_delay_frames = 0;
        state.preview_voice_frames = 0;

        state.preview_typer.reset(
            target_line != nullptr
                ? engine::core::utf8_count(target_line->text.c_str())
                : 0);
    }

    bool scene_changed = false;

    if (state.stage_fade.phase == stage_fade_phase::None) {
        if (preview) {
            scene_changed = state.preview_shown_valid &&
                            target_scene != state.preview_shown_scene;
        } else {
            scene_changed = state.stage_initialized &&
                            (target_scene != state.stage_scene ||
                             target_background != state.stage_background);
        }
    }

    if (scene_changed) {
        if (preview) {
            start_stage_fade(state,
                             {.scene = state.preview_shown_scene,
                              .line = state.preview_shown_line},
                             state.stage_background);
        } else {
            start_stage_fade(
                state, {.scene = state.stage_scene, .line = state.stage_line},
                state.stage_background);
        }
    }

    const bool was_fading_in = state.stage_fade.phase == stage_fade_phase::In;

    if (state.stage_fade.phase == stage_fade_phase::In) {
        if (state.export_mode) {
            ++state.stage_fade.frames;

            state.stage_fade.alpha = std::min(
                1.0f, static_cast<float>(state.stage_fade.frames) /
                          static_cast<float>(pacing_frames(
                              static_cast<double>(
                                  play::stage_motion::scene_fade_seconds),
                              state.export_frame_rate)));

            if (state.stage_fade.frames >=
                pacing_frames(
                    static_cast<double>(play::stage_motion::scene_fade_seconds),
                    state.export_frame_rate)) {
                state.stage_fade.alpha = 1.0f;
                state.stage_fade.phase = stage_fade_phase::Out;
                state.stage_fade.frames = 0;
            }
        } else {
            state.stage_fade.alpha +=
                frame.dt / play::stage_motion::scene_fade_seconds;

            if (state.stage_fade.alpha >= 1.0f) {
                state.stage_fade.alpha = 1.0f;
                state.stage_fade.phase = stage_fade_phase::Out;
            }
        }
    } else if (state.stage_fade.phase == stage_fade_phase::Out) {
        if (state.export_mode) {
            ++state.stage_fade.frames;

            state.stage_fade.alpha = std::max(
                0.0f,
                1.0f - static_cast<float>(state.stage_fade.frames) /
                           static_cast<float>(pacing_frames(
                               static_cast<double>(
                                   play::stage_motion::scene_fade_seconds),
                               state.export_frame_rate)));

            if (state.stage_fade.frames >=
                pacing_frames(
                    static_cast<double>(play::stage_motion::scene_fade_seconds),
                    state.export_frame_rate)) {
                state.stage_fade.alpha = 0.0f;
                state.stage_fade.phase = stage_fade_phase::None;
                state.stage_fade.frames = 0;
            }
        } else {
            state.stage_fade.alpha -=
                frame.dt / play::stage_motion::scene_fade_seconds;

            if (state.stage_fade.alpha <= 0.0f) {
                state.stage_fade.alpha = 0.0f;
                state.stage_fade.phase = stage_fade_phase::None;
            }
        }
    }

    const bool committed =
        was_fading_in && state.stage_fade.phase == stage_fade_phase::Out;

    if (committed) {
        if (preview) {
            state.preview_shown_scene = target_scene;
            state.preview_shown_line = target_line_index;
            state.preview_shown_valid = true;
        } else {
            state.stage_scene = target_scene;
            state.stage_line = target_line_index;
        }

        state.stage_background = target_background;
        state.stage_initialized = true;
    }

    const bool fade_active = state.stage_fade.phase != stage_fade_phase::None;
    const bool draw_old = state.stage_fade.phase == stage_fade_phase::In;

    const data::script_line *draw_line = target_line;
    const std::string *draw_image = target_image;

    if (draw_old) {
        const std::size_t draw_scene = state.stage_fade.scene;
        const std::size_t draw_line_index = state.stage_fade.line;

        if (draw_scene != SIZE_MAX && draw_line_index != SIZE_MAX) {
            draw_line = line_at(*script, draw_scene, draw_line_index);
        } else {
            draw_line = nullptr;
        }

        draw_image = &state.stage_fade.background;
    }

    draw_stage_background(game, frame, state, draw_image);

    const float sprite_opacity =
        fade_active ? 1.0f - state.stage_fade.alpha : 1.0f;

    draw_stage_sprites(game, frame, state, draw_line, sprite_opacity);

    if (fade_active && state.stage_fade.alpha > 0.0f) {
        const engine::ui::rect screen{.x = 0.0f,
                                      .y = 0.0f,
                                      .w = static_cast<float>(frame.dp_width),
                                      .h = static_cast<float>(frame.dp_height)};

        frame.draw->fill(
            screen,
            engine::ui::color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(
                    std::clamp(state.stage_fade.alpha, 0.0f, 1.0f) * 255.0f)});
    }

    if (!fade_active && (state.dialogue_scroll_scene != target_scene ||
                         state.dialogue_scroll_line != target_line_index)) {
        state.dialogue_scroll_scene = target_scene;
        state.dialogue_scroll_line = target_line_index;

        engine::ui::widget_state &scroll =
            frame.state(engine::ui::widget_key("script-dialogue-scroll"));

        scroll.scroll = 0.0f;
        scroll.scroll_shown = 0.0f;
    }

    draw_script_dialogue(game, frame, fade_active ? &empty_line : target_line,
                         preview && !fade_active ? &state.preview_typer
                                                 : nullptr);

    if (preview) {
        if (!fade_active) {
            state.preview_shown_scene = target_scene;
            state.preview_shown_line = target_line_index;
            state.preview_shown_valid = true;
            state.stage_background = target_background;
            state.stage_initialized = true;
        }
    } else if (!fade_active) {
        state.stage_scene = target_scene;
        state.stage_line = target_line_index;
        state.stage_background = target_background;
        state.stage_initialized = true;
    }

    if (!preview || fade_active || state.black.blocking()) {
        return;
    }

    if (state.preview_line < state.preview_end &&
        state.played_token != state.preview_line) {
        state.played_token = state.preview_line;
        start_preview_line(game, state, map, target_scene, target_line);
    }

    state.preview_typer.advance(frame.dt);

    if (state.export_mode) {
        ++state.preview_typer_frames;

        const int characters = target_line != nullptr
                                   ? static_cast<int>(engine::core::utf8_count(
                                         target_line->text.c_str()))
                                   : 0;

        const int typing_frames = std::max(
            1, static_cast<int>(std::ceil(static_cast<double>(characters) *
                                          state.export_frame_rate /
                                          video::export_typing_speed)));

        if (state.preview_typer_frames >= typing_frames) {
            state.preview_typer.finish();
        }
    }

    if (state.voice_mode == voice_preview_mode::Line) {
        if (state.voice_pending || !state.voice_finished ||
            !state.preview_typer.complete()) {
            return;
        }

        advance_script_preview(game);

        return;
    }

    if (!state.preview_typer.complete()) {
        state.preview_timer = 0.0f;
        return;
    }

    if (state.export_mode) {
        ++state.preview_delay_frames;

        if (state.preview_delay_frames >=
            pacing_frames(preview_auto_delay, state.export_frame_rate)) {
            advance_script_preview(game);
        }

        return;
    }

    state.preview_timer += frame.dt;

    if (state.preview_timer >= preview_auto_delay) {
        advance_script_preview(game);
    }
}
} // namespace manotete::game::ui::script_edit
