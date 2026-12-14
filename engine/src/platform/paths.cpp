#include "manotete/engine/platform/paths.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <stdexcept>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform {
namespace {
bool directory_exists(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_DIRECTORY;
}

/** The asset folders relative to the executable, from the nearest one outwards.
    Views because the search only joins them onto a base path. */
constexpr std::array<std::string_view, 4> suffixes = {
    "assets",
    "../assets",
    "../../assets",
    "../../../assets",
};

/** The folders the game keeps under the user data directory. Views because
    they are only joined onto the user path. */
constexpr std::array<std::string_view, 6> directories = {
    "characters", "maps", "cache", "cache/blobs", "cache/digests", "session",
};

std::string find_assets(const std::string &base) {
    const auto found =
        std::ranges::find_if(suffixes, [&base](std::string_view suffix) {
            return directory_exists(file::join(base, suffix));
        });

    if (found == std::end(suffixes)) {
        return {};
    }

    return file::join(base, *found);
}
} // namespace

std::string pref_directory() {
    char *user = SDL_GetPrefPath("Manotete", "Manotete");

    if (user == nullptr) {
        return {};
    }

    std::string result = user;
    SDL_free(user);
    return result;
}

struct paths::impl {
    std::string user;
    std::string assets;
};

paths::paths() : impl_(std::make_unique<impl>()) {
    impl_->user = pref_directory();

    if (impl_->user.empty()) {
        throw std::runtime_error(std::string("failed to resolve user data "
                                             "directory: ") +
                                 SDL_GetError());
    }

    const char *base = SDL_GetBasePath();
    impl_->assets = base != nullptr ? find_assets(base) : std::string();

    if (impl_->assets.empty()) {
        impl_->assets = "assets";
    }

    for (std::string_view directory : directories) {
        file::make_dir(file::join(impl_->user, directory));
    }

    core::log_info(i18n::key::logUserDataDirectory, impl_->user.c_str());

    core::log_info(i18n::key::logAssetsDirectory, impl_->assets.c_str());
}

paths::~paths() = default;

const std::string &paths::user() const { return impl_->user; }

const std::string &paths::assets() const { return impl_->assets; }

std::string paths::user_join(std::string_view path) const {
    return file::join(impl_->user, path);
}
} // namespace manotete::engine::platform
