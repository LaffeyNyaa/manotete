#ifndef MANOTETE_APPS_LAUNCHER_H
#define MANOTETE_APPS_LAUNCHER_H

#include <memory>

#include "manotete/apps/command_line.h"
#include "manotete/apps/console_host.h"

namespace manotete::engine::gpu {
class renderer;
}

namespace manotete::engine::platform {
class app;
}

namespace manotete::engine::ui {
class context;
}

namespace manotete::apps {
/// Starts and drives one run mode, consulting the console handshake for
/// control events that arrived before SDL's event queue existed.
class launcher {
  public:
    /// @param console Console handshake owned by the caller for the whole run.
    explicit launcher(console_host &console);

    ~launcher();
    launcher(const launcher &) = delete;
    launcher &operator=(const launcher &) = delete;
    launcher(launcher &&) = delete;
    launcher &operator=(launcher &&) = delete;

    /// Runs the windowed game until the window closes; the launch request only
    /// decides whether the shader cache starts clear.
    /// @param args Parsed launch request.
    /// @return Zero.
    /// @throws std::bad_alloc or std::runtime_error when the window, renderer
    ///         or UI context cannot be created.
    [[nodiscard]] int run_windowed(const command_line &args);

    /// Runs an import or a headless server, still polling SDL's event queue so
    /// a terminal control event arrives as SDL_EVENT_QUIT.
    /// @param args Parsed launch request selecting the headless mode.
    /// @return One of `exit_code`.
    /// @throws std::bad_alloc or std::runtime_error when the headless server
    ///         allocates its state.
    [[nodiscard]] int run_headless(const command_line &args);

    /// Holds the transition black until the shader warm-up and glyph prebake
    /// finish, so nothing pops in late.
    /// @param app Platform window driving the splash.
    /// @param gpu Renderer whose shader cache is warming up.
    /// @param ui Context that draws the splash and bakes glyphs.
    /// @return False when the window closed meanwhile.
    /// @throws std::bad_alloc when splash text buffers allocate.
    [[nodiscard]] static bool
    run_loading_splash(manotete::engine::platform::app &app,
                       manotete::engine::gpu::renderer &gpu,
                       manotete::engine::ui::context &ui);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_LAUNCHER_H
