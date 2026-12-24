#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
int frame_count_for(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}
} // namespace
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::play_line_music(script_state &state,
                                         const data::map *map,
                                         const data::script_line *line) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;

    if (state.export_mode) {
        return;
    }

    std::string wanted;
    float gain = 1.0F;

    if (map != nullptr && line != nullptr) {
        const std::optional<std::size_t> music =
            map->music_index(line->music_id);

        if (music.has_value()) {
            wanted = game.data()->path(map->musics.at(*music).rel);
            gain = map->musics.at(*music).gain;
        }
    }

    if (wanted == state.preview_music_path) {
        return;
    }

    if (game.audio() == nullptr) {
        return;
    }

    state.preview_music_path = wanted;

    if (wanted.empty()) {
        game.audio()->stop_music();
    } else {
        game.audio()->play_music(wanted, gain, true);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::start_preview_line(
    script_state &state, const data::map *map, std::size_t scene,
    const data::script_line *line) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    game.script_ui().stop_voice_preview(state);

    state.preview_timer = 0.0F;
    state.voice_mode = voice_preview_mode::None;
    state.voice_pending = false;
    state.voice_finished = false;
    state.voice_remaining = 0.0F;
    state.preview_delay_frames = 0;
    state.preview_typer_frames = 0;
    state.preview_voice_frames = 0;

    if (state.export_mode) {
        if (state.export_voice_durations != nullptr &&
            state.preview_line < state.export_voice_durations->size()) {
            const double seconds =
                (*state.export_voice_durations).at(state.preview_line);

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

    game.script_ui().play_line_music(state, map, line);

    if (line == nullptr || !line->voice_ready || line->voice.empty()) {
        return;
    }

    state.voice_mode = voice_preview_mode::Line;

    if (game.script_ui().request_voice_preview(
            state, line->voice, game.script_ui().scene_of(scene)) == 0) {
        state.voice_mode = voice_preview_mode::None;
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
