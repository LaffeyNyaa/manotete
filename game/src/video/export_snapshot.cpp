#include "manotete/game/video/export_snapshot.h"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
void export_job::snapshot_plan(export_detail::export_job_state &state,
                               core::game &game) {
    const data::script_document *script = game.script_ui().current_script();
    const data::map *map = game.script_ui().bound_map();

    if (script == nullptr) {
        throw std::runtime_error("missing script");
    }

    export_plan &plan = state.plan;
    plan = export_plan{};
    plan.frame_rate = state.chosen.frame_rate;
    plan.voice_volume = game.settings().voice_volume;
    plan.music_volume = game.settings().music_volume;
    plan.pcm_path = export_job::make_pcm_path();

    const std::size_t line_count = std::accumulate(
        script->scenes.begin(), script->scenes.end(), std::size_t{0},
        [](std::size_t total, const data::script_scene_entry &scene) {
            return total + scene.lines.size();
        });

    plan.lines.reserve(line_count);

    // A script usually repeats one track across many lines, so a track's
    // resolved path is built once per track rather than once per line.
    const std::size_t music_count = map != nullptr ? map->musics.size() : 0U;

    std::vector<std::string> music_paths(music_count);
    std::vector<float> music_gains(music_count);
    std::vector<bool> music_resolved(music_count, false);

    for (std::size_t scene_index = 0; scene_index < script->scenes.size();
         ++scene_index) {
        const data::script_scene_entry &scene = script->scenes.at(scene_index);

        const bool map_scene_valid =
            map != nullptr && scene.map_scene.has_value() &&
            std::cmp_less(*scene.map_scene, map->scenes.size());

        const bool indoor_echo =
            map_scene_valid &&
            map->scenes.at(static_cast<std::size_t>(*scene.map_scene))
                .indoor_echo;

        for (const data::script_line &line : scene.lines) {
            export_line out;
            out.text = line.text;
            out.script_scene = static_cast<int>(scene_index);
            out.scene = scene.map_scene;
            out.indoor_echo = indoor_echo;

            if (line.voice_ready && !line.voice.empty()) {
                out.voice_path = game.data()->path(line.voice);
            }

            if (map_scene_valid) {
                const std::optional<std::size_t> index =
                    map->music_index(line.music_id);

                if (index) {
                    const std::size_t music = *index;

                    if (!music_resolved.at(music)) {
                        music_resolved.at(music) = true;

                        music_paths.at(music) =
                            game.data()->path(map->musics.at(music).rel);

                        music_gains.at(music) = map->musics.at(music).gain;
                    }

                    out.music_path = music_paths.at(music);
                    out.music_gain = music_gains.at(music);
                }
            }

            plan.lines.push_back(std::move(out));
        }
    }
}
} // namespace manotete::game::video
