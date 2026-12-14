#ifndef MANOTETE_GAME_CORE_HEADLESS_H
#define MANOTETE_GAME_CORE_HEADLESS_H

#include <memory>
#include <string>
#include <string_view>

namespace manotete::game::core {
struct state;

/** A headless run owns its state through a unique pointer; the state's
    destructor is out of line, so every owner includes its definition. */
using state_handle = std::unique_ptr<state>;

/** Creates the bare state a headless run owns: nothing but the user data, the
    saved options and the language, so no window, renderer, interface, audio
    device or inference module is created. */
state_handle open_headless_state();

/** Opens the user data directory, loads the saved options and their language,
    and loads the character and map store. Throws std::runtime_error when the
    data directory cannot be opened, which both headless runs report as the
    reason they stopped. */
void load_user_data(state &game);

/** Imports one map or character package into the user data directory; false
    after logging the already-localized reason when the package was refused. */
bool headless_import(const std::string &package_path);

/** A room served from the saved new-game options without a local client, so
    this machine only hosts and never plays: no window, renderer, interface or
    audio device is created. */
class headless_server {
  public:
    headless_server();

    ~headless_server();

    headless_server(const headless_server &) = delete;
    headless_server &operator=(const headless_server &) = delete;
    headless_server(headless_server &&) = delete;
    headless_server &operator=(headless_server &&) = delete;

    /** Resolves the saved options and the requested map, then starts the room;
        false after logging the localized reason when it cannot start. */
    bool open(std::string_view map_query);

    /** Advances the room by one frame; false once it closed or a quit arrived.
     */
    bool tick();

    /** Whether the room stopped on an error instead of a quit request. */
    [[nodiscard]] bool failed() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_HEADLESS_H
