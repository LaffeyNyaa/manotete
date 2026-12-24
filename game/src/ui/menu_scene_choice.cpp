#include "manotete/game/ui/menu_scene_choice.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <random>
#include <ranges>

#include "manotete/game/play/room.h"

namespace manotete::game::ui {
namespace {
bool scene_has_player(const play::room &state, int scene) {
    return std::ranges::any_of(
        state.players, [scene](const play::player &member) {
            return member.info.in_game != 0 && member.info.scene == scene;
        });
}

/// Random scene of the map, never `exclude`; when `require_player` is set only
/// a scene somebody stands in counts. Empty when nothing matches.
struct menu_scene_choice_local {
    static std::optional<int> random_scene(const play::room &state,
                                           std::optional<int> exclude,
                                           bool require_player,
                                           std::mt19937 &random);
};

std::optional<int> menu_scene_choice_local::random_scene(
    const play::room &state, std::optional<int> exclude, bool require_player,
    std::mt19937 &random) {
    std::size_t candidates = 0;
    std::optional<int> chosen;

    for (std::size_t index = 0; index < state.map.scenes.size(); ++index) {
        const int scene = static_cast<int>(index);

        if (exclude == scene) {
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

std::optional<int> choose_scene(const play::room &state,
                                const camera_scene_choice &choice,
                                std::mt19937 &random) {
    if (choice.speaking.has_value() &&
        static_cast<std::size_t>(*choice.speaking) < state.map.scenes.size()) {
        return choice.speaking;
    }

    const std::optional<int> occupied = menu_scene_choice_local::random_scene(
        state, choice.current, true, random);

    if (occupied.has_value()) {
        return occupied;
    }

    if (choice.current.has_value() &&
        scene_has_player(state, *choice.current)) {
        return std::nullopt;
    }

    return menu_scene_choice_local::random_scene(state, choice.current, false,
                                                 random);
}
} // namespace manotete::game::ui
