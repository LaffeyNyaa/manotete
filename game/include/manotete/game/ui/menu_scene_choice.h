#ifndef MANOTETE_GAME_UI_MENU_SCENE_CHOICE_H
#define MANOTETE_GAME_UI_MENU_SCENE_CHOICE_H

#include <optional>
#include <random>

namespace manotete::game::play {
struct room;
}

namespace manotete::game::ui {
/// The camera's current scene and the scene of the on-screen line, each empty
/// when there is none; bundled because two loose values at a call site can
/// trade places.
struct camera_scene_choice {
    std::optional<int> current;
    std::optional<int> speaking;
};

/// The scene the camera should watch next. While a line is on screen it returns
/// that line's scene, which is the watched one and so keeps the camera there,
/// so two people talking never send the camera to an empty neighbour and
/// straight back. Otherwise it returns a random scene where players stand, and
/// only when nobody stands anywhere another scene. An empty answer stays on the
/// current scene when the map has nothing better to offer.
class scene_chooser {
  public:
    static std::optional<int> choose_scene(const play::room &state,
                                           const camera_scene_choice &choice,
                                           std::mt19937 &random);

  private:
    static std::optional<int> random_scene(const play::room &state,
                                           std::optional<int> exclude,
                                           bool require_player,
                                           std::mt19937 &random);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_SCENE_CHOICE_H
