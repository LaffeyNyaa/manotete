#include "script_edit_preview.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/state.h"

#include "script_assets.h"
#include "script_edit_document.h"
#include "script_edit_voice_preview.h"

namespace mano::game::ui::script_edit {

namespace {

/** Seconds each direction of the preview's black mask takes. */
constexpr float preview_black_fade = 0.5f;

/** Minimum time the mask stays fully black, so both ends of a preview read as a
    deliberate transition rather than a flash. */
constexpr float preview_black_hold = 1.0f;

int frame_count_for(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}

std::size_t total_lines(const data::script_document &script) {
    std::size_t total = 0;

    for (const data::script_scene_entry &scene : script.scenes) {
        total += scene.lines.size();
    }

    return total;
}

float preview_black_alpha(const preview_black &black) {
    return std::clamp(black.alpha, 0.0f, 1.0f);
}

} // namespace

void play_line_music(core::state &game, script_state &state,
                     const data::map *map, const data::script_line *line) {
    if (state.export_mode) {
        return;
    }

    std::string wanted;
    float gain = 1.0f;

    if (map != nullptr && line != nullptr) {
        const std::size_t music = map->music_index(line->music_id);

        if (music != SIZE_MAX) {
            wanted = game.data->path(map->musics[music].rel);
            gain = map->musics[music].gain;
        }
    }

    if (wanted == state.preview_music_path) {
        return;
    }

    state.preview_music_path = wanted;

    if (game.audio == nullptr) {
        return;
    }

    if (wanted.empty()) {
        game.audio->stop_music();
    } else {
        game.audio->play_music(wanted, gain, true);
    }
}

void start_preview_line(core::state &game, script_state &state,
                        const data::map *map, std::size_t scene,
                        const data::script_line *line) {
    stop_voice_preview(game, state);

    state.preview_timer = 0.0f;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0f;
    state.preview_delay_frames = 0;
    state.preview_typer_frames = 0;
    state.preview_voice_frames = 0;

    if (state.export_mode) {
        if (state.export_voice_durations != nullptr &&
            state.preview_line < state.export_voice_durations->size()) {
            const double seconds =
                (*state.export_voice_durations)[state.preview_line];

            if (seconds > 0.0) {
                state.voice_mode = voice_preview_mode::Line;

                state.preview_voice_frames =
                    frame_count_for(seconds, state.export_frame_rate);

                state.voice_remaining = static_cast<float>(seconds);
                state.voice_finished = state.preview_voice_frames <= 0;
            }
        }

        return;
    }

    play_line_music(game, state, map, line);

    if (line == nullptr || !line->voice_ready || line->voice.empty()) {
        return;
    }

    state.voice_mode = voice_preview_mode::Line;

    if (request_voice_preview(game, state, line->voice,
                              scene_of(game, scene)) == 0) {
        state.voice_mode = voice_preview_mode::None;
    }
}

void begin_preview_closing(core::state &game, script_state &state) {
    if (state.black.closing) {
        return;
    }

    state.black.closing = true;
    state.black.phase = preview_black_phase::Cover;
    state.black.held = 0.0f;

    stop_voice_preview(game, state);
    state.preview_music_path.clear();

    if (game.audio != nullptr && !state.export_mode) {
        game.audio->stop_music();
    }
}

void finish_preview_content(core::state &game, script_state &state) {
    stop_voice_preview(game, state);

    state.preview_active = false;
    state.preview_scene_only = false;
    state.preview_timer = 0.0f;
    state.preview_end = 0;
    state.preview_shown_valid = false;
    state.stage_fade = stage_fade{};
    state.stage_background.clear();
    state.stage_initialized = false;
    state.chrome_visible = true;
    state.played_token = SIZE_MAX;
    state.preview_music_path.clear();

    state.preview_typer = typewriter{};
    state.preview_typer_line = SIZE_MAX;
    state.preview_assets.clear();

    if (game.audio != nullptr && !state.export_mode) {
        game.audio->stop_music();
    }
}

void update_preview_black(core::state &game, script_state &state, float delta) {
    preview_black &black = state.black;

    switch (black.phase) {
    case preview_black_phase::Cover:
        black.alpha += delta / preview_black_fade;

        if (black.alpha < 1.0f) {
            break;
        }

        black.alpha = 1.0f;
        black.phase = preview_black_phase::Hold;
        black.held = 0.0f;

        if (black.closing) {
            finish_preview_content(game, state);
        }

        break;
    case preview_black_phase::Hold:
        black.held += delta;

        if (black.held < preview_black_hold) {
            break;
        }

        if (!black.closing &&
            !script_assets::ready(game, state.preview_assets)) {
            break;
        }

        black.phase = preview_black_phase::Reveal;
        break;
    case preview_black_phase::Reveal:
        black.alpha -= delta / preview_black_fade;

        if (black.alpha > 0.0f) {
            break;
        }

        black.alpha = 0.0f;
        black.phase = preview_black_phase::None;
        black.closing = false;

        break;
    default:
        break;
    }
}

void start_stage_fade(script_state &state, std::size_t scene, std::size_t line,
                      bool line_valid, const std::string &background) {
    state.stage_fade.phase = stage_fade_phase::In;
    state.stage_fade.frames = 0;
    state.stage_fade.alpha = 0.0f;
    state.stage_fade.scene = scene;
    state.stage_fade.line = line;
    state.stage_fade.line_valid = line_valid;
    state.stage_fade.background = background;
}

void begin_script_preview(core::state &game, bool scene_only) {
    if (game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    std::size_t start = 0;
    std::size_t end = total_lines(*script);

    if (scene_only && state.scene_index < script->scenes.size()) {
        for (std::size_t scene = 0; scene < state.scene_index; ++scene) {
            start += script->scenes[scene].lines.size();
        }

        end = start + script->scenes[state.scene_index].lines.size();
    } else if (scene_only) {
        end = 0;
    }

    stop_voice_preview(game, state);

    if (start >= end) {
        return;
    }

    state.preview_line = start;
    state.preview_end = end;
    state.preview_timer = 0.0f;
    state.black = preview_black{};
    state.preview_shown_valid = false;
    state.preview_shown_scene = SIZE_MAX;
    state.preview_shown_line = SIZE_MAX;
    state.stage_fade = stage_fade{};
    state.stage_background.clear();
    state.stage_initialized = false;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0f;
    state.played_token = SIZE_MAX;
    state.preview_active = true;
    state.preview_scene_only = scene_only;
    state.chrome_visible = false;
    state.preview_music_path.clear();

    if (!state.export_mode) {
        state.black.phase = preview_black_phase::Cover;
    }

    state.preview_typer = typewriter{};
    state.preview_typer_line = SIZE_MAX;

    if (scene_only) {
        state.preview_assets =
            script_assets::scene_paths(game, state.scene_index);
    } else {
        state.preview_assets = script_assets::script_paths(game);
    }

    script_assets::prefetch(game, state.preview_assets);

    if (game.audio != nullptr && !state.export_mode) {
        game.audio->stop_music();
    }
}

void end_script_preview(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;

    if (!state.preview_active) {
        return;
    }

    if (state.export_mode) {
        finish_preview_content(game, state);
        state.black = preview_black{};

        return;
    }

    begin_preview_closing(game, state);
}

void advance_script_preview(core::state &game) {
    if (game.script_view == nullptr || !game.script_view->preview_active) {
        return;
    }

    script_state &state = *game.script_view;

    if (state.preview_line + 1 >= state.preview_end) {
        end_script_preview(game);
        return;
    }

    stop_voice_preview(game, state);

    ++state.preview_line;
    state.preview_timer = 0.0f;
    state.played_token = SIZE_MAX;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0f;
    state.preview_typer_frames = 0;
    state.preview_voice_frames = 0;
    state.preview_delay_frames = 0;
}

void draw_script_preview_black(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    const float alpha = preview_black_alpha(state.black);

    if (alpha <= 0.0f) {
        return;
    }

    frame_state &frame = game.ui->frame();

    frame.draw->fill(
        frame.viewport,
        engine::ui::color{
            0, 0, 0,
            static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)});
}

} // namespace mano::game::ui::script_edit
