#ifndef MANOTETE_ENGINE_PLATFORM_APP_H
#define MANOTETE_ENGINE_PLATFORM_APP_H

#include <functional>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

namespace manotete::engine::platform {
struct frame {
    int width;
    int height;
    int pixel_width;
    int pixel_height;
};

/// Owns the SDL window and the main loop.
class app {
  public:
    struct config {
        std::string title;
        int width = 1280;
        int height = 720;
        bool vsync = true;
    };

    struct callbacks {
        std::function<void(const SDL_Event &)> on_event;

        /// Receives the same size block as `on_draw`, so the four measures of a
        /// window cannot arrive in the wrong order in either callback.
        std::function<void(const frame &)> on_update;

        std::function<void(const frame &)> on_draw;
    };

    /// @throws std::runtime_error when SDL or the window cannot be created.
    /// @throws std::bad_alloc on failure.
    explicit app(const config &app_config);

    ~app();
    app(const app &) = delete;
    app &operator=(const app &) = delete;
    app(app &&) = delete;
    app &operator=(app &&) = delete;

    /// Runs until stop is called or the window is closed.
    void run(const callbacks &app_callbacks);

    void stop();

    [[nodiscard]] SDL_Window *window() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_APP_H
