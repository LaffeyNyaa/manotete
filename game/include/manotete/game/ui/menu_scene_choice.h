#pragma once

#include <random>

namespace manotete::game::play {
struct room;
}

namespace manotete::game::ui {

/** The scene the camera should watch next. While a line is on screen it returns
    that line's scene, which is the watched one and so keeps the camera there,
   so two people talking never send the camera to an empty neighbour and
   straight back. Otherwise it returns a random scene where players stand, and
   only when nobody stands anywhere another scene. -1 stays on the current scene
   when the map has nothing better to offer. */
int choose_scene(const play::room &state, int current, int speaking,
                 std::mt19937 &random);

} // namespace manotete::game::ui
