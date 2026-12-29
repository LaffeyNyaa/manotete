#include "manotete/engine/platform/app.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"

static const int DEFAULT_WINDOW_WIDTH = 1280;

static const int DEFAULT_WINDOW_HEIGHT = 720;

struct mano_app {
    SDL_Window *window;

#ifdef _WIN32
    HICON icon_big;
    HICON icon_small;
#else
    SDL_GLContext context;
#endif

    bool running;

    int width;
    int height;
    int pixel_width;
    int pixel_height;
    bool size_dirty;
};

#ifdef _WIN32
typedef struct icon_side {
    int width;
    int height;
} icon_side;

static const wchar_t *const ICON_GROUP_TYPE = MAKEINTRESOURCEW(14);

static const wchar_t *const ICON_FRAME_TYPE = MAKEINTRESOURCEW(3);

// The icon groups are collected through an array of ids, so a resource walk
// never allocates inside the callback.
static BOOL CALLBACK append_icon_group(HMODULE module, LPCWSTR type,
                                       LPWSTR name, LONG_PTR context) {
    (void)module;
    (void)type;

    if (context == 0) {
        return FALSE;
    }

    int *groups = (int *)(intptr_t)context;
    const size_t limit = (size_t)groups[0];
    const size_t count = (size_t)groups[1];

    if (count >= limit) {
        return FALSE;
    }

    groups[2U + count] = (int)(intptr_t)name;
    groups[1] = (int)(count + 1U);
    return TRUE;
}

static HICON load_icon_from_group(HMODULE module, int group_id,
                                  icon_side side) {
    HRSRC group =
        FindResourceW(module, MAKEINTRESOURCEW(group_id), ICON_GROUP_TYPE);

    if (group == NULL) {
        return NULL;
    }

    LPVOID group_data = LockResource(LoadResource(module, group));

    if (group_data == NULL) {
        return NULL;
    }

    const int frame_id = LookupIconIdFromDirectoryEx(
        (PBYTE)group_data, TRUE, side.width, side.height, LR_DEFAULTCOLOR);

    if (frame_id == 0) {
        return NULL;
    }

    HRSRC frame =
        FindResourceW(module, MAKEINTRESOURCEW(frame_id), ICON_FRAME_TYPE);

    if (frame == NULL) {
        return NULL;
    }

    LPVOID frame_data = LockResource(LoadResource(module, frame));

    if (frame_data == NULL) {
        return NULL;
    }

    return CreateIconFromResourceEx(
        (PBYTE)frame_data, SizeofResource(module, frame), TRUE, 0x00030000,
        side.width, side.height, LR_DEFAULTCOLOR);
}

static HICON load_window_icon(icon_side side) {
    const HMODULE module = GetModuleHandleW(NULL);

    // Room for 32 groups: an executable ships a handful, and the walk stops at
    // the array's end instead of allocating per group.
    int groups[2U + 32U] = {32, 0, 0};

    EnumResourceNamesW(module, ICON_GROUP_TYPE, &append_icon_group,
                       (LONG_PTR)groups);

    for (size_t index = 0U; index < (size_t)groups[1]; ++index) {
        HICON icon = load_icon_from_group(module, groups[2U + index], side);

        if (icon != NULL) {
            return icon;
        }
    }

    return NULL;
}

static void install_window_icon(SDL_Window *window, HICON *big, HICON *small) {
    const SDL_PropertiesID properties = SDL_GetWindowProperties(window);

    HWND handle = (HWND)SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);

    if (handle == NULL) {
        return;
    }

    const icon_side big_side = {GetSystemMetrics(SM_CXICON),
                                GetSystemMetrics(SM_CYICON)};

    const icon_side small_side = {GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON)};

    *big = load_window_icon(big_side);
    *small = load_window_icon(small_side);

    if (*big != NULL) {
        SendMessageW(handle, WM_SETICON, (WPARAM)ICON_BIG, (LPARAM)*big);
        SetClassLongPtrW(handle, GCLP_HICON, (LONG_PTR)*big);
    }

    if (*small != NULL) {
        SendMessageW(handle, WM_SETICON, (WPARAM)ICON_SMALL, (LPARAM)*small);
        SetClassLongPtrW(handle, GCLP_HICONSM, (LONG_PTR)*small);
    }
}
#endif

#ifndef _WIN32
#ifdef __ANDROID__
static bool configure_gl_attributes(void) {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_ES) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#else
static bool configure_gl_attributes(void) {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#endif
#endif

#if !defined(_WIN32) && !defined(__ANDROID__)
static unsigned int drm_vendor(const char *name) {
    char path[128];

    const int written =
        snprintf(path, sizeof(path), "/sys/class/drm/%s/device/vendor", name);

    if (written < 0 || (size_t)written >= sizeof(path)) {
        return 0U;
    }

    SDL_ClearError();
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");

    if (file == NULL) {
        return 0U;
    }

    char text[32] = {0};
    unsigned int vendor = 0U;
    const size_t count = SDL_ReadIO(file, text, sizeof(text) - 1U);

    if (count > 0U) {
        text[count] = '\0';
        vendor = (unsigned int)strtoul(text, NULL, 16);
    }

    (void)SDL_CloseIO(file);
    return vendor;
}

typedef struct drm_scan {
    int card_count;
    int amd_count;
    bool nvidia;
} drm_scan;

// Counts the plain `card<N>` entries the DRM class lists; SDL's enumeration
// replaces the POSIX directory walk and ends early once a discrete card is
// known, because one is all the environment switch needs.
static SDL_EnumerationResult scan_drm_card(void *userdata, const char *dirname,
                                           const char *fname) {
    (void)dirname;
    drm_scan *scan = userdata;

    if (fname == NULL || strncmp(fname, "card", 4) != 0) {
        return SDL_ENUM_CONTINUE;
    }

    // Only plain card names count: `card0-eDP-1` names a connector.
    const char *cursor = fname + 4;

    if (cursor[0] == '\0') {
        return SDL_ENUM_CONTINUE;
    }

    for (const char *character = cursor; *character != '\0'; ++character) {
        if (*character < '0' || *character > '9') {
            return SDL_ENUM_CONTINUE;
        }
    }

    ++scan->card_count;
    const unsigned int vendor = drm_vendor(fname);

    if (vendor == 0x10deU) {
        scan->nvidia = true;
        return SDL_ENUM_SUCCESS;
    }

    if (vendor == 0x1002U) {
        ++scan->amd_count;
    }

    return SDL_ENUM_CONTINUE;
}

// Sets the environment variables that make a hybrid Linux desktop render on the
// discrete card instead of the integrated one.
static void prefer_discrete_gpu(void) {
    SDL_ClearError();

    drm_scan scan = {0, 0, false};

    if (!SDL_EnumerateDirectory("/sys/class/drm", scan_drm_card, &scan)) {
        // A host without the DRM class has nothing to prefer.
        if (!scan.nvidia && scan.card_count == 0) {
            return;
        }
    }

    if (scan.nvidia) {
        // SDL_setenv_unsafe is the portable stand-in for POSIX `setenv`: the
        // change reaches the process environment the GL loader reads. It is
        // not thread-safe, which is fine here because this runs before any
        // window, thread or log sink exists.
        (void)SDL_setenv_unsafe("__NV_PRIME_RENDER_OFFLOAD", "1", 1);

        (void)SDL_setenv_unsafe("__NV_PRIME_RENDER_OFFLOAD_PROVIDER",
                                "NVIDIA-G0", 1);

        (void)SDL_setenv_unsafe("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 1);

        mano_log_message(MANO_LOG_LEVEL_INFO, "logPreferNvidiaPrime");
    } else if (scan.amd_count > 0 && scan.card_count > 1) {
        (void)SDL_setenv_unsafe("DRI_PRIME", "1", 1);
        mano_log_message(MANO_LOG_LEVEL_INFO, "logPreferAmdPrime");
    }
}
#endif

#ifndef _WIN32
static void log_gl_context(void) {
    int got_major = 0;
    int got_minor = 0;
    int got_profile = 0;

    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &got_major);
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &got_minor);
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &got_profile);

    // The template spells its placeholders `%d`, so the attributes are passed
    // as plain ints.
    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logGlContext", got_major,
                          got_minor, got_profile);
}
#endif

static void cache_size(mano_app_t *app) {
    if (!app->size_dirty && app->width > 0 && app->height > 0) {
        return;
    }

    int fresh_width = 0;
    int fresh_height = 0;

    SDL_GetWindowSize(app->window, &fresh_width, &fresh_height);

    if (fresh_width <= 0 || fresh_height <= 0) {
        return;
    }

    int fresh_pixel_width = fresh_width;
    int fresh_pixel_height = fresh_height;

    (void)SDL_GetWindowSizeInPixels(app->window, &fresh_pixel_width,
                                    &fresh_pixel_height);

    app->width = fresh_width;
    app->height = fresh_height;
    app->pixel_width = fresh_pixel_width;
    app->pixel_height = fresh_pixel_height;
    app->size_dirty = false;
}

mano_status_t mano_app_create(const mano_app_config_t *config,
                              mano_app_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

#if !defined(_WIN32) && !defined(__ANDROID__)
    prefer_discrete_gpu();
#endif

    mano_app_t *app = calloc(1U, sizeof(mano_app_t));

    if (app == NULL) {
        return MANO_ERR_ALLOC;
    }

    app->size_dirty = true;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        free(app);
        return MANO_ERR_IO;
    }

#ifndef _WIN32
    if (!configure_gl_attributes()) {
        SDL_Quit();
        free(app);
        return MANO_ERR_IO;
    }
#endif

    const char *title =
        config != NULL && config->title != NULL ? config->title : "";

    const int window_width = config != NULL && config->width > 0
                                 ? config->width
                                 : DEFAULT_WINDOW_WIDTH;

    const int window_height = config != NULL && config->height > 0
                                  ? config->height
                                  : DEFAULT_WINDOW_HEIGHT;

    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;

#ifndef _WIN32
    flags |= SDL_WINDOW_OPENGL;
#endif

    app->window = SDL_CreateWindow(title, window_width, window_height, flags);

    if (app->window == NULL) {
        SDL_Quit();
        free(app);
        return MANO_ERR_IO;
    }

    (void)SDL_SetWindowPosition(app->window, SDL_WINDOWPOS_CENTERED,
                                SDL_WINDOWPOS_CENTERED);

#ifdef _WIN32
    install_window_icon(app->window, &app->icon_big, &app->icon_small);
#else
    // The window icon is a PNG, and decoding it needs the image module, which
    // has no C implementation yet, so the platform default icon stays.
#endif

#ifndef _WIN32
    app->context = SDL_GL_CreateContext(app->window);

    if (app->context == NULL) {
        SDL_DestroyWindow(app->window);
        SDL_Quit();
        free(app);
        return MANO_ERR_IO;
    }

    // The swap interval in `config` belongs to the renderer, which reads the
    // same configuration; the window and its context never consume it.
    log_gl_context();
#endif

    app->running = true;
    *out = app;
    return MANO_OK;
}

void mano_app_destroy(mano_app_t *app) {
    if (app == NULL) {
        return;
    }

    app->running = false;

#ifndef _WIN32
    if (app->context != NULL) {
        SDL_GL_DestroyContext(app->context);
        app->context = NULL;
    }
#endif

    if (app->window != NULL) {
        SDL_DestroyWindow(app->window);
        app->window = NULL;
    }

#ifdef _WIN32
    if (app->icon_big != NULL) {
        DestroyIcon(app->icon_big);
        app->icon_big = NULL;
    }

    if (app->icon_small != NULL) {
        DestroyIcon(app->icon_small);
        app->icon_small = NULL;
    }
#endif

    SDL_Quit();
    free(app);
}

void mano_app_run(mano_app_t *app, const mano_app_callbacks_t *callbacks) {
    if (app == NULL) {
        return;
    }

    void *user = callbacks != NULL ? callbacks->user : NULL;

    while (app->running) {
        SDL_Event event;

        while (SDL_PollEvent(&event)) {
            if (callbacks != NULL && callbacks->on_event != NULL) {
                callbacks->on_event(user, &event);
            }

            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                app->running = false;
            }

            if (event.type == SDL_EVENT_WINDOW_RESIZED ||
                event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) {
                app->size_dirty = true;
            }
        }

        if (!app->running) {
            break;
        }

        cache_size(app);

        // A minimised or not-yet-mapped window has no usable surface, so the
        // callbacks stay out until a size arrives.
        if (app->width <= 0 || app->height <= 0) {
            SDL_Delay(1);
            continue;
        }

        const mano_app_frame_t frame = {app->width, app->height,
                                        app->pixel_width, app->pixel_height};

        if (callbacks != NULL && callbacks->on_update != NULL) {
            callbacks->on_update(user, &frame);
        }

        if (callbacks != NULL && callbacks->on_draw != NULL) {
            callbacks->on_draw(user, &frame);
        }
    }
}

void mano_app_stop(mano_app_t *app) {
    if (app == NULL) {
        return;
    }

    app->running = false;
}

SDL_Window *mano_app_window(const mano_app_t *app) {
    return app == NULL ? NULL : app->window;
}
