#include "manotete/engine/platform/paths.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform {
namespace {
/// The asset folders relative to the executable, from the nearest one outwards.
/// Views because the search only joins them onto a base path.
constexpr std::array<std::string_view, 4> suffixes = {
    "assets",
    "../assets",
    "../../assets",
    "../../../assets",
};

/// The folders the game keeps under the user data directory. Views because
/// they are only joined onto the user path.
constexpr std::array<std::string_view, 6> directories = {
    "characters", "maps", "cache", "cache/blobs", "cache/digests", "session",
};
} // namespace

struct paths::impl {
    static bool directory_exists(const std::string &path);

    /// The asset folder under `base`, or empty when none of the suffixes
    /// exists.
    static std::string find_assets(std::string_view base);

    std::string user;
    std::string assets;
};

bool paths::impl::directory_exists(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_DIRECTORY;
}

std::string paths::impl::find_assets(std::string_view base) {
    // The ranges algorithm returns a class iterator here, so the qualified-auto
    // suggestion does not compile.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found =
        std::ranges::find_if(suffixes, [&base](std::string_view suffix) {
            return directory_exists(
                file::join({.directory = base, .name = suffix}));
        });

    if (found == std::end(suffixes)) {
        return {};
    }

    return file::join({.directory = base, .name = *found});
}

std::string paths::pref_directory() {
    const auto release = [](char *text) { SDL_free(text); };

    // An empty organisation is the only call that yields a single-level
    // directory on every platform: Windows and Unix append the organisation
    // whenever it is not empty, while Android ignores both arguments
    // entirely. A null organisation crashes the platform backends instead,
    // and an org of "Manotete" is what nested the data directory until
    // version 0.3.3.
    const std::unique_ptr<char, decltype(release)> user(
        SDL_GetPrefPath("", "Manotete"), release);

    if (user == nullptr) {
        return {};
    }

    return {user.get()};
}

paths::paths() : impl_(std::make_unique<impl>()) {
    impl_->user = paths::pref_directory();

    if (impl_->user.empty()) {
        throw std::runtime_error(std::string("failed to resolve user data "
                                             "directory: ") +
                                 SDL_GetError());
    }

    const char *raw_base = SDL_GetBasePath();

    if (raw_base != nullptr) {
        impl_->assets = impl::find_assets(std::string_view{raw_base});
    }

    if (impl_->assets.empty()) {
        impl_->assets = "assets";
    }

    for (std::string_view directory : directories) {
        file::file_io::make_dir(
            file::join({.directory = impl_->user, .name = directory}));
    }

    core::log_info(i18n::key::logUserDataDirectory, impl_->user);

    core::log_info(i18n::key::logAssetsDirectory, impl_->assets);
}

paths::~paths() = default;

const std::string &paths::user() const { return impl_->user; }

const std::string &paths::assets() const { return impl_->assets; }

std::string paths::user_join(std::string_view path) const {
    return file::join({.directory = impl_->user, .name = path});
}
} // namespace manotete::engine::platform
