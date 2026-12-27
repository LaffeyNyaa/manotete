#include "manotete/engine/platform/app.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <vector>

#if !defined(_WIN32) && !defined(__ANDROID__)
#include <array>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

#include <dirent.h>
#endif

#include <SDL3/SDL.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

#ifndef _WIN32
#include "manotete/engine/media/image.h"

#include "icon_embedded.h"
#endif

namespace manotete::engine::platform {
#ifdef _WIN32
namespace {
/// One icon resource size, bundled so the width and height cannot arrive
/// swapped.
struct icon_side {
    int width = 0;
    int height = 0;
};
} // namespace
#endif

struct app::impl {
    SDL_Window *window = nullptr;

#ifdef _WIN32
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
#else
    SDL_GLContext context = nullptr;
#endif

    bool running = false;

    int width = 0;
    int height = 0;
    int pixel_width = 0;
    int pixel_height = 0;
    bool size_dirty = true;

    /// Brings the cached sizes back in step with the window when an event
    /// marked them dirty, so the frame getters answer off the cache.
    void cache_size();

#ifdef _WIN32
    /// Records one enumerated icon-group identifier; taskbar and title bar want
    /// the same multi-size icon the executable's resource already carries, so
    /// the window is built from it instead of a decoded PNG.
    /// @throws std::bad_alloc when a container or string grows.
    static BOOL CALLBACK append_icon_group(HMODULE module, LPCWSTR type,
                                           LPWSTR name, LONG_PTR context);

    /// The icon resource frame nearest `side` inside one icon group, baked at
    /// exactly that size so the shell never resamples it.
    static HICON load_icon_from_group(HMODULE module, int group_id,
                                      icon_side side);

    /// Picks the group whose best frame reaches closest to the wanted size.
    /// @throws std::bad_alloc when a container or string grows.
    static HICON load_window_icon(icon_side side);

    /// The window icon alone would vanish when the video driver recreates the
    /// HWND, so the class icons keep it on every future window of this class.
    static void install_window_icon(SDL_Window *window, HICON &big,
                                    HICON &small);
#endif

#ifndef _WIN32
    /// Asks SDL for the GL context version and buffers the one backend draws
    /// through.
    static bool configure_gl_attributes();
#endif

#if !defined(_WIN32) && !defined(__ANDROID__)
    /// @return The DRM vendor id one card reports, or zero when it cannot be
    /// read.
    static unsigned int drm_vendor(std::string_view name);

    /// Offloads rendering to the discrete card on a hybrid Linux machine, where
    /// the default device is the integrated one.
    static void prefer_discrete_gpu();
#endif
};

#ifdef _WIN32
namespace {
/// The RT_ macros route through the narrow mapping in a non-UNICODE
/// translation unit, so the wide resource calls carry the wide ids.
const wchar_t *const icon_group_type = MAKEINTRESOURCEW(14);

const wchar_t *const icon_frame_type = MAKEINTRESOURCEW(3);
} // namespace
#endif

#ifdef __ANDROID__
bool app::impl::configure_gl_attributes() {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_ES) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#elif !defined(_WIN32)
bool app::impl::configure_gl_attributes() {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 4) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                               SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
#endif

#ifdef _WIN32
BOOL CALLBACK app::impl::append_icon_group([[maybe_unused]] HMODULE module,
                                           [[maybe_unused]] LPCWSTR type,
                                           LPWSTR name, LONG_PTR context) {
    try {
        auto *groups = std::bit_cast<std::vector<int> *>(context);

        const int identifier =
            static_cast<int>(std::bit_cast<std::uintptr_t>(name));

        groups->push_back(identifier);
        return TRUE;
    } catch (...) {
        return FALSE;
    }
}

HICON app::impl::load_icon_from_group(HMODULE module, int group_id,
                                      icon_side side) {
    HRSRC group =
        FindResourceW(module, MAKEINTRESOURCEW(group_id), icon_group_type);

    if (group == nullptr) {
        return nullptr;
    }

    LPVOID group_data = LockResource(LoadResource(module, group));

    if (group_data == nullptr) {
        return nullptr;
    }

    const int frame_id =
        LookupIconIdFromDirectoryEx(static_cast<PBYTE>(group_data), TRUE,
                                    side.width, side.height, LR_DEFAULTCOLOR);

    if (frame_id == 0) {
        return nullptr;
    }

    HRSRC frame =
        FindResourceW(module, MAKEINTRESOURCEW(frame_id), icon_frame_type);

    if (frame == nullptr) {
        return nullptr;
    }

    LPVOID frame_data = LockResource(LoadResource(module, frame));

    if (frame_data == nullptr) {
        return nullptr;
    }

    return CreateIconFromResourceEx(
        static_cast<PBYTE>(frame_data), SizeofResource(module, frame), TRUE,
        0x00030000, side.width, side.height, LR_DEFAULTCOLOR);
}

HICON app::impl::load_window_icon(icon_side side) {
    const HMODULE module = GetModuleHandleW(nullptr);
    std::vector<int> groups;

    EnumResourceNamesW(module, icon_group_type, &append_icon_group,
                       std::bit_cast<LONG_PTR>(&groups));

    for (const int group_id : groups) {
        HICON icon = impl::load_icon_from_group(module, group_id, side);

        if (icon != nullptr) {
            return icon;
        }
    }

    return nullptr;
}

void app::impl::install_window_icon(SDL_Window *window, HICON &big,
                                    HICON &small) {
    const SDL_PropertiesID properties = SDL_GetWindowProperties(window);

    HWND handle = static_cast<HWND>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));

    if (handle == nullptr) {
        return;
    }

    big = impl::load_window_icon({
        .width = GetSystemMetrics(SM_CXICON),
        .height = GetSystemMetrics(SM_CYICON),
    });

    small = impl::load_window_icon({
        .width = GetSystemMetrics(SM_CXSMICON),
        .height = GetSystemMetrics(SM_CYSMICON),
    });

    if (big != nullptr) {
        SendMessageW(handle, WM_SETICON, static_cast<WPARAM>(ICON_BIG),
                     std::bit_cast<LPARAM>(big));

        SetClassLongPtrW(handle, GCLP_HICON, std::bit_cast<LONG_PTR>(big));
    }

    if (small != nullptr) {
        SendMessageW(handle, WM_SETICON, static_cast<WPARAM>(ICON_SMALL),
                     std::bit_cast<LPARAM>(small));

        SetClassLongPtrW(handle, GCLP_HICONSM, std::bit_cast<LONG_PTR>(small));
    }
}
#endif

#if !defined(_WIN32) && !defined(__ANDROID__)
unsigned int app::impl::drm_vendor(std::string_view name) {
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

void app::impl::prefer_discrete_gpu() {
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

        const std::string_view cursor{entry->d_name + 4};

        const bool plain = std::ranges::all_of(cursor, [](char character) {
            return character >= '0' && character <= '9';
        });

        if (!plain) {
            continue;
        }

        ++card_count;
        const unsigned int vendor = impl::drm_vendor(entry->d_name);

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

app::app(const config &app_config) : impl_(std::make_unique<impl>()) {
#if !defined(_WIN32) && !defined(__ANDROID__)
    impl::prefer_discrete_gpu();
#endif

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        throw std::runtime_error(std::string("failed to initialize SDL: ") +
                                 SDL_GetError());
    }

#ifndef _WIN32
    if (!impl::configure_gl_attributes()) {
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

#ifdef _WIN32
    impl::install_window_icon(impl_->window, impl_->icon_big,
                              impl_->icon_small);
#else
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

#endif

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

#ifdef _WIN32
    if (impl_->icon_big != nullptr) {
        DestroyIcon(impl_->icon_big);
        impl_->icon_big = nullptr;
    }

    if (impl_->icon_small != nullptr) {
        DestroyIcon(impl_->icon_small);
        impl_->icon_small = nullptr;
    }

#endif

    SDL_Quit();
}

void app::impl::cache_size() {
    if (!size_dirty && width > 0 && height > 0) {
        return;
    }

    int fresh_width = 0;
    int fresh_height = 0;

    SDL_GetWindowSize(window, &fresh_width, &fresh_height);

    if (fresh_width <= 0 || fresh_height <= 0) {
        return;
    }

    int fresh_pixel_width = fresh_width;
    int fresh_pixel_height = fresh_height;

    SDL_GetWindowSizeInPixels(window, &fresh_pixel_width, &fresh_pixel_height);

    width = fresh_width;
    height = fresh_height;
    pixel_width = fresh_pixel_width;
    pixel_height = fresh_pixel_height;
    size_dirty = false;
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

            if (event.type == SDL_EVENT_WINDOW_RESIZED ||
                event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) {
                impl_->size_dirty = true;
            }
        }

        if (!impl_->running) {
            break;
        }

        impl_->cache_size();

        if (impl_->width <= 0 || impl_->height <= 0) {
            SDL_Delay(1);
            continue;
        }

        const frame current_frame{
            .width = impl_->width,
            .height = impl_->height,
            .pixel_width = impl_->pixel_width,
            .pixel_height = impl_->pixel_height,
        };

        if (app_callbacks.on_update) {
            app_callbacks.on_update(current_frame);
        }

        if (app_callbacks.on_draw) {
            app_callbacks.on_draw(current_frame);
        }
    }
}

void app::stop() { impl_->running = false; }

SDL_Window *app::window() const { return impl_->window; }
} // namespace manotete::engine::platform
