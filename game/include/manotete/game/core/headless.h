#ifndef MANOTETE_GAME_CORE_HEADLESS_H
#define MANOTETE_GAME_CORE_HEADLESS_H

#include <memory>
#include <string>
#include <string_view>

namespace manotete::game::core {
class game;

/// A headless run owns its game through a unique pointer; game's destructor is
/// out of line, so every owner includes its definition.
using state_handle = std::unique_ptr<game>;

/// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
/// Creates the bare game a headless run owns: nothing but the user data, the
/// saved options and the language, so no window, renderer, interface, audio
/// device or inference module is created.
/// @return The owned game instance.
/// @throws std::bad_alloc when allocating the instance fails.
state_handle open_headless_state();

/// Package import entry point for the headless command-line modes.
class headless_ops {
  public:
    /// Imports one map or character package into the user data directory.
    /// @param package_path Package file to import.
    /// @return False after logging the already-localized reason when refused.
    /// @throws std::bad_alloc when allocating import buffers fails.
    static bool headless_import(const std::string &package_path);
};

/// A room served from the saved new-game options without a local client, so
/// this machine only hosts and never plays: no window, renderer, interface or
/// audio device is created.
class headless_server {
  public:
    headless_server();

    ~headless_server();

    headless_server(const headless_server &) = delete;
    headless_server &operator=(const headless_server &) = delete;
    headless_server(headless_server &&) = delete;
    headless_server &operator=(headless_server &&) = delete;

    /// Resolves the saved options and the requested map, then starts the room.
    /// @param map_query Display name or id of the map to host.
    /// @return False after logging the localized reason when it cannot start.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    bool open(std::string_view map_query);

    /// Advances the room by one frame.
    /// @return False once it closed or a quit arrived.
    /// @throws std::bad_alloc when polling or flushing allocates.
    bool tick();

    /// Whether the room stopped on an error instead of a quit request.
    /// @return True when the room ended on an error.
    [[nodiscard]] bool failed() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_HEADLESS_H
