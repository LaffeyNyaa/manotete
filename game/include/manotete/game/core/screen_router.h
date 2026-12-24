#ifndef MANOTETE_GAME_CORE_SCREEN_ROUTER_H
#define MANOTETE_GAME_CORE_SCREEN_ROUTER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manotete::game::core {
class game;

enum class screen : std::uint8_t {
    Menu = 0,
    Settings,
    About,
    CharacterList,
    CharacterEdit,
    MapList,
    MapEdit,
    SceneEdit,
    ScriptList,
    ScriptEdit,
    NewGame,
    JoinGame,
    RoleSelect,
    Loading,
    PlayState,
    RecordingManager,
    Replay,
};

/// Owns the active screen, its fade and the menu-only black cover.
class screen_router {
  public:
    explicit screen_router(game &owner);

    ~screen_router();
    screen_router(const screen_router &) = delete;
    screen_router &operator=(const screen_router &) = delete;
    screen_router(screen_router &&) = delete;
    screen_router &operator=(screen_router &&) = delete;

    void set_screen(screen target);
    void dispatch();

    /// Advances the fade and runs the side effects of the screen it reveals.
    /// @param delta Seconds elapsed since the previous frame.
    /// @throws std::bad_alloc when a transition side effect allocates.
    void update_transition(float delta);

    /// Drops the texture cache once the frame is covered, so a texture
    /// destroyed under a screen that still draws it never reads as a flash.
    /// @throws std::bad_alloc when cache teardown allocates.
    void release_pending_assets();

    void set_assets_release_pending(bool value);
    void set_transition_library_hold(bool value);
    void set_cover(float value);

    /// Drives the menu cover towards `target`; the cover is only meaningful
    /// while the menu is visible.
    /// @param target Cover opacity in [0, 1].
    /// @param speed Approach speed in opacity units per second.
    /// @param delta Seconds elapsed since the previous frame.
    void approach_cover(float target, float speed, float delta);

    [[nodiscard]] screen current_screen() const;
    [[nodiscard]] screen pending_screen() const;
    [[nodiscard]] float transition_alpha() const;
    [[nodiscard]] bool transition_pending() const;
    [[nodiscard]] bool assets_release_pending() const;
    [[nodiscard]] bool transition_library_hold() const;
    [[nodiscard]] float menu_cover() const;
    [[nodiscard]] std::vector<std::string> &transition_assets();
    [[nodiscard]] const std::vector<std::string> &transition_assets() const;
    void clear_transition_assets();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_SCREEN_ROUTER_H
