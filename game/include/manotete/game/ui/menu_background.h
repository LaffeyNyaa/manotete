#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_H

#include <memory>
#include <string>

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
struct menu_subtitle;

/// Plays one recording as the main menu backdrop: the scene, its standing
/// sprites and a fading subtitle for the audible utterance. The recording's
/// timeline advances in real time while the watched scene wanders on its own,
/// preferring a scene somebody talks in, then one where people are or next to
/// people, and only then an empty one. A switch of the watched scene never
/// interrupts the subtitle, whose line fades on its own schedule.
class menu_background {
  public:
    /// Starts loading `directory` on a worker thread.
    menu_background(core::game &game, std::string directory);

    ~menu_background();

    menu_background(const menu_background &) = delete;
    menu_background &operator=(const menu_background &) = delete;
    menu_background(menu_background &&) = delete;
    menu_background &operator=(menu_background &&) = delete;

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Advances the recording, the camera changes and the subtitle.
    void update();

    void draw(engine::ui::frame &frame);

    /// True once the recording and its first random position are ready.
    [[nodiscard]] bool ready() const;

    /// True once the recording cannot serve as a backdrop: it failed to open
    /// or holds less than the start margin the backdrop seeks past.
    [[nodiscard]] bool failed() const;

    /// True once the recording played to its end.
    [[nodiscard]] bool ended() const;

    /// The loaded recording, so the rotation can tell which directory is
    /// playing and drop it from the bag even while its successor is still
    /// loading.
    [[nodiscard]] const std::string &directory() const;

    /// The line the watched recording is saying, so the overlay can draw the
    /// subtitle on the readout layer above every screen.
    [[nodiscard]] const menu_subtitle &subtitle() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_H
