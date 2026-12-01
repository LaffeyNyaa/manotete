#pragma once

#include <array>
#include <cstddef>
#include <random>

#include "mano/game/play/room.h"

namespace mano::game::ui {

/** How the backdrop camera ranks the places it may move to: one somebody is
    talking in, then one where people are or that stands next to people, and
    finally one nobody is in. */
enum class scene_tier { Speaking, Alive, Empty };

/** Whether somebody stands in `scene`. */
inline bool scene_has_player(const play::room &state, int scene) {
    for (const play::player &member : state.players) {
        if (member.info.in_game != 0 && member.info.scene == scene) {
            return true;
        }
    }

    return false;
}

/** Whether a scene next to `scene` holds somebody, which makes the empty scene
    itself worth watching: the audience keeps seeing the neighbourhood. */
inline bool scene_next_to_player(const play::room &state, int scene) {
    if (scene < 0 ||
        static_cast<std::size_t>(scene) >= state.map.scenes.size()) {
        return false;
    }

    const play::scene &entry =
        state.map.scenes[static_cast<std::size_t>(scene)];

    for (const int neighbour : entry.adjacent) {
        if (scene_has_player(state, neighbour)) {
            return true;
        }
    }

    return false;
}

/** Whether `scene` belongs to `tier`; `speaking` is the scene somebody talks in
    right now, or -1 while the backdrop hears nobody. */
inline bool scene_in_tier(const play::room &state, int scene, scene_tier tier,
                          int speaking) {
    switch (tier) {
    case scene_tier::Speaking:
        return scene == speaking;

    case scene_tier::Alive:
        return scene_has_player(state, scene) ||
               scene_next_to_player(state, scene);

    case scene_tier::Empty:
        return !scene_has_player(state, scene);
    }

    return false;
}

/** Random scene of `tier`, never `exclude`; -1 when that tier is empty, so the
    camera walks down the tiers instead of leaving the map. The caller owns the
    engine, which keeps a test able to replay the pick. */
inline int random_scene(const play::room &state, int exclude, scene_tier tier,
                        int speaking, std::mt19937 &random) {
    std::size_t candidates = 0;
    int chosen = -1;

    for (std::size_t index = 0; index < state.map.scenes.size(); ++index) {
        const int scene = static_cast<int>(index);

        if (scene == exclude || !scene_in_tier(state, scene, tier, speaking)) {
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

/** The scene the camera should watch next: the tiers are searched in order and
    the first one with a candidate decides, with the random draw as the
    tie-break inside it. -1 keeps the camera on its scene when the map has no
    other one to offer. */
inline int choose_scene(const play::room &state, int current, int speaking,
                        std::mt19937 &random) {
    const std::array<scene_tier, 3> tiers{scene_tier::Speaking,
                                          scene_tier::Alive, scene_tier::Empty};

    for (const scene_tier tier : tiers) {
        const int scene = random_scene(state, current, tier, speaking, random);

        if (scene >= 0) {
            return scene;
        }
    }

    return -1;
}

} // namespace mano::game::ui
