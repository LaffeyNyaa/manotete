#include "manotete/game/ui/menu_scene_choice.h"

#include <algorithm>
#include <cstddef>
#include <random>

#include "manotete/game/play/room.h"

namespace manotete::game::ui {
namespace {
bool scene_has_player(const play::room &state, int scene) {
    return std::ranges::any_of(
        state.players, [scene](const play::player &member) {
            return member.info.in_game != 0 && member.info.scene == scene;
        });
}

/** Random scene of the map, never `exclude`; when `require_player` is set only
    a scene somebody stands in counts. -1 when nothing matches. */
int random_scene(const play::room &state, int exclude, bool require_player,
                 std::mt19937 &random) {
    std::size_t candidates = 0;
    int chosen = -1;

    for (std::size_t index = 0; index < state.map.scenes.size(); ++index) {
        const int scene = static_cast<int>(index);

        if (scene == exclude) {
            continue;
        }

        if (require_player && !scene_has_player(state, scene)) {
            continue;
        }

        ++candidates;

        std::uniform_int_distribution<std::size_t> draw(0, candidates - 1);

        if (draw(random) == 0) {
            chosen = scene;
        }
    }

    return chosen;
}
} // namespace

int choose_scene(const play::room &state, const camera_scene_choice &choice,
                 std::mt19937 &random) {
    const int current = choice.current;
    const int speaking = choice.speaking;

    if (speaking >= 0 &&
        static_cast<std::size_t>(speaking) < state.map.scenes.size()) {
        return speaking;
    }

    const int occupied = random_scene(state, current, true, random);

    if (occupied >= 0) {
        return occupied;
    }

    if (scene_has_player(state, current)) {
        return -1;
    }

    return random_scene(state, current, false, random);
}
} // namespace manotete::game::ui
