#ifndef MANOTETE_APPS_CONSOLE_HOST_H
#define MANOTETE_APPS_CONSOLE_HOST_H

#include <memory>

namespace manotete::apps {
/// Owns the Windows terminal handshake with the game loop. A windowed build
/// owns no console, so attach lets logs reach the terminal and turns Ctrl+C or
/// closing it into a quit; on other platforms the queries are no-ops.
class console_host {
  public:
    console_host();
    ~console_host();
    console_host(const console_host &) = delete;
    console_host &operator=(const console_host &) = delete;
    console_host(console_host &&) = delete;
    console_host &operator=(console_host &&) = delete;

    /// Attaches to the parent console and installs the control handler; must
    /// run before SDL initializes, because the handler pushes SDL_EVENT_QUIT.
    void attach();

    /// @return True once a terminal control event asked the game to quit;
    ///         always false where the platform has no control handler.
    [[nodiscard]] bool interrupted() const;

    /// Releases a terminal that is closing and waiting for this process; a
    /// no-op where the platform has no control handler.
    void finish_shutdown() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_CONSOLE_HOST_H
