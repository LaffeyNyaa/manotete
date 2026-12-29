#ifndef MANO_ENGINE_PLATFORM_APP_TYPES_H
#define MANO_ENGINE_PLATFORM_APP_TYPES_H

#include <SDL3/SDL.h>

/// The logical and pixel size of the window for one frame, passed to the update
/// and draw callbacks as one block.
typedef struct mano_app_frame {
    int width;
    int height;
    int pixel_width;
    int pixel_height;
} mano_app_frame_t;

/// What the window is created with. `title` is borrowed, UTF-8 and
/// NUL-terminated; a width or height of zero or less falls back to `1280` x
/// `720`.
typedef struct mano_app_config {
    const char *title;
    int width;
    int height;
    bool vsync;
} mano_app_config_t;

/// The frame loop's callbacks; any of them may be NULL. `user` is passed back
/// unchanged to each one, and every value a callback reads is borrowed for the
/// call only.
typedef struct mano_app_callbacks {
    void *user;

    /// Receives each polled SDL event before the loop acts on it.
    void (*on_event)(void *user, const SDL_Event *event);

    /// Receives the same size block as `on_draw`, so the four measures of a
    /// window cannot arrive in the wrong order in either callback.
    void (*on_update)(void *user, const mano_app_frame_t *frame);

    void (*on_draw)(void *user, const mano_app_frame_t *frame);
} mano_app_callbacks_t;

#endif // MANO_ENGINE_PLATFORM_APP_TYPES_H
