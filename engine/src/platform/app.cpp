#include "manotete/engine/platform/app.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>

#if !defined(_WIN32) && !defined(__ANDROID__)
#include <array>
#include <cstdlib>
#include <format>
#include <string>

#include <dirent.h>
#endif

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"

#include "icon_embedded.h"

namespace manotete::engine::platform {
struct app::impl {
    SDL_Window *window = nullptr;

#ifndef _WIN32
    SDL_GLContext context = nullptr;
#endif

    bool running = false;
};

namespace {
#ifdef __ANDROID__
bool configure_gl_attributes() {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_ES) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#elif !defined(_WIN32)
bool configure_gl_attributes() {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#endif

#if !defined(_WIN32) && !defined(__ANDROID__)
unsigned int drm_vendor(const char *name) {
    const std::string path =
        std::format("/sys/class/drm/{}/device/vendor", name);

    FILE *file = std::fopen(path.c_str(), "r");

    if (file == nullptr) {
        return 0;
    }

    std::array<char, 32> text{};
    unsigned int vendor = 0;

    if (std::fgets(text.data(), static_cast<int>(text.size()), file) !=
        nullptr) {
        vendor =
            static_cast<unsigned int>(std::strtoul(text.data(), nullptr, 16));
    }

    std::fclose(file);
    return vendor;
}

void prefer_discrete_gpu() {
    DIR *dir = opendir("/sys/class/drm");

    if (dir == nullptr) {
        return;
    }

    int card_count = 0;
    int amd_count = 0;
    bool nvidia = false;
    const dirent *entry = nullptr;

    while ((entry = readdir(dir)) != nullptr) {
        if (std::strncmp(entry->d_name, "card", 4) != 0) {
            continue;
        }

        const char *cursor = entry->d_name + 4;

        const bool plain = std::all_of(
            cursor, cursor + std::strlen(cursor), [](char character) {
                return character >= '0' && character <= '9';
            });

        if (!plain) {
            continue;
        }

        ++card_count;
        const unsigned int vendor = drm_vendor(entry->d_name);

        if (vendor == 0x10deu) {
            nvidia = true;
        } else if (vendor == 0x1002u) {
            ++amd_count;
        }
    }

    closedir(dir);

    if (nvidia) {
        setenv("__NV_PRIME_RENDER_OFFLOAD", "1", 1);
        setenv("__NV_PRIME_RENDER_OFFLOAD_PROVIDER", "NVIDIA-G0", 1);
        setenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 1);

        core::log_info(i18n::key::logPreferNvidiaPrime);
    } else if (amd_count > 0 && card_count > 1) {
        setenv("DRI_PRIME", "1", 1);
        core::log_info(i18n::key::logPreferAmdPrime);
    }
}
#endif
} // namespace

app::app(const config &app_config) : impl_(std::make_unique<impl>()) {
#if !defined(_WIN32) && !defined(__ANDROID__)
    prefer_discrete_gpu();
#endif

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        throw std::runtime_error(std::string("failed to initialize SDL: ") +
                                 SDL_GetError());
    }

#ifndef _WIN32
    if (!configure_gl_attributes()) {
        SDL_Quit();

        throw std::runtime_error(
            std::string("failed to request the pinned GL context version: ") +
            SDL_GetError());
    }
#endif

    const int window_width = app_config.width > 0 ? app_config.width : 1280;
    const int window_height = app_config.height > 0 ? app_config.height : 720;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;

#ifndef _WIN32
    flags |= SDL_WINDOW_OPENGL;
#endif

    impl_->window = SDL_CreateWindow(app_config.title.c_str(), window_width,
                                     window_height, flags);

    if (impl_->window == nullptr) {
        SDL_Quit();

        throw std::runtime_error(std::string("failed to create window: ") +
                                 SDL_GetError());
    }

    SDL_SetWindowPosition(impl_->window, SDL_WINDOWPOS_CENTERED,
                          SDL_WINDOWPOS_CENTERED);

    std::optional<media::image> icon = media::image::decode(
        static_cast<const std::uint8_t *>(window_256_png), window_256_png_size);

    if (icon) {
        SDL_Surface *surface = SDL_CreateSurfaceFrom(
            icon->width, icon->height, SDL_PIXELFORMAT_RGBA32,
            icon->pixels.data(), icon->width * 4);

        if (surface != nullptr) {
            SDL_SetWindowIcon(impl_->window, surface);
            SDL_DestroySurface(surface);
        }
    }

#ifndef _WIN32
    impl_->context = SDL_GL_CreateContext(impl_->window);

    if (impl_->context == nullptr) {
        SDL_DestroyWindow(impl_->window);
        impl_->window = nullptr;
        SDL_Quit();

        throw std::runtime_error(
            std::string("failed to create the pinned OpenGL context: ") +
            SDL_GetError());
    }

    int got_major = 0;
    int got_minor = 0;
    int got_profile = 0;
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &got_major);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &got_minor);
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &got_profile);

    core::log_info(i18n::key::logGlContext, got_major, got_minor, got_profile);
#endif

    impl_->running = true;
}

app::~app() {
#ifndef _WIN32
    if (impl_->context != nullptr) {
        SDL_GL_DestroyContext(impl_->context);
        impl_->context = nullptr;
    }
#endif

    if (impl_->window != nullptr) {
        SDL_DestroyWindow(impl_->window);
        impl_->window = nullptr;
    }

    SDL_Quit();
}

void app::run(const callbacks &app_callbacks) {
    while (impl_->running) {
        SDL_Event event;

        while (SDL_PollEvent(&event)) {
            if (app_callbacks.on_event) {
                app_callbacks.on_event(event);
            }

            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                impl_->running = false;
            }
        }

        if (!impl_->running) {
            break;
        }

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(impl_->window, &width, &height);

        if (width <= 0 || height <= 0) {
            SDL_Delay(1);
            continue;
        }

        int pixel_width = width;
        int pixel_height = height;
        SDL_GetWindowSizeInPixels(impl_->window, &pixel_width, &pixel_height);

        if (app_callbacks.on_update) {
            app_callbacks.on_update(width, height, pixel_width, pixel_height);
        }

        if (app_callbacks.on_draw) {
            const frame current_frame{
                .width = width,
                .height = height,
                .pixel_width = pixel_width,
                .pixel_height = pixel_height,
            };

            app_callbacks.on_draw(current_frame);
        }
    }
}

void app::stop() { impl_->running = false; }

SDL_Window *app::window() const { return impl_->window; }
} // namespace manotete::engine::platform
