#ifndef MANOTETE_GAME_CORE_MENU_BACKDROP_H
#define MANOTETE_GAME_CORE_MENU_BACKDROP_H

#include <cstddef>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace manotete::game::ui {
class menu_background;
} // namespace manotete::game::ui

namespace manotete::game::core {
class game;

/// Owns the rotating menu recording backdrop and its random source.
class menu_backdrop {
  public:
    explicit menu_backdrop(game &owner);

    ~menu_backdrop();
    menu_backdrop(const menu_backdrop &) = delete;
    menu_backdrop &operator=(const menu_backdrop &) = delete;
    menu_backdrop(menu_backdrop &&) = delete;
    menu_backdrop &operator=(menu_backdrop &&) = delete;

    /// Starts the random recording that fills the main menu background, if any
    /// recording is playable, and queues the short-recording cleanup. Runs its
    /// listing and loading on worker threads; returning from a normal screen
    /// keeps the recording already playing.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void refresh();

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Advances the backdrop on every screen: audio, playback and scene
    /// switches keep running until a play screen stops it.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update();

    /// Releases the backdrop and its audio when loading or a playable room
    /// takes over.
    /// @throws std::bad_alloc when cached resources are rebuilt.
    void stop();

    /// Draws the main menu background behind the menu controls.
    /// @throws std::bad_alloc when drawing allocates.
    void draw();

    /// Reconciles the rotation with the recordings the library lists: gone
    /// directories leave the bag and a backdrop whose recording vanished stops
    /// its playback, voices and music at once.
    /// @throws std::bad_alloc when pruning the rotation allocates.
    void sync_library();

    /// Runs the sweep and rescan deferred while the session recording was
    /// finalizing.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update_cleanup();

    /// Releases both backdrops before the worker pools are joined.
    /// @throws std::bad_alloc or std::runtime_error when backdrop teardown
    ///         stops audio.
    void shutdown();

    /// Picks one index from the rotation bag using this instance's generator,
    /// never a process-wide static.
    /// @param count Number of candidates, greater than zero.
    /// @return An index in [0, count).
    std::size_t pick_random(std::size_t count);

    [[nodiscard]] bool started() const;
    void set_started(bool value);
    [[nodiscard]] bool cleanup_pending() const;
    void set_cleanup_pending(bool value);
    [[nodiscard]] const std::string &directory() const;
    [[nodiscard]] ui::menu_background *current();
    [[nodiscard]] ui::menu_background *next();
    [[nodiscard]] std::unique_ptr<ui::menu_background> &next_slot();
    [[nodiscard]] std::vector<std::string> &queue();
    [[nodiscard]] std::vector<std::string> &failed();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_MENU_BACKDROP_H
