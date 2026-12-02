#pragma once

#include <random>

namespace mano::game::play {
struct room;
}

namespace mano::game::ui {

/** The scene the camera should watch next: the tiers are searched in order and
    the first one with a candidate decides, with the random draw as the
    tie-break inside it. -1 keeps the camera on its scene when the map has no
    other one to offer. */
int choose_scene(const play::room &state, int current, int speaking,
                 std::mt19937 &random);

} // namespace mano::game::ui
