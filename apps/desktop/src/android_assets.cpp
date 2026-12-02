#include "mano/apps/android_assets.h"

#include <cstdint>
#include <exception>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

namespace mano::apps {
namespace {

bool assets_current(const std::string &base, const char *version) {
    std::string stored;

    try {
        stored = mano::engine::platform::file::read_text(
            mano::engine::platform::file::join(base, "assets.version"));
    } catch (const std::exception &) {
        return false;
    }

    return stored == version;
}

void write_asset_marker(const std::string &base, const char *version) {
    mano::engine::platform::file::write_text(
        mano::engine::platform::file::join(base, "assets.version"), version);
}

bool extract_asset(const std::string &base, const std::string &name) {
    const std::string source =
        mano::engine::platform::file::join("assets", name);

    const std::string target = mano::engine::platform::file::join(
        mano::engine::platform::file::join(base, "assets"), name);

    const std::size_t slash = target.find_last_of("/\\");

    if (slash != std::string::npos &&
        !mano::engine::platform::file::make_dir(target.substr(0, slash))) {
        return false;
    }

    try {
        const std::vector<std::uint8_t> data =
            mano::engine::platform::file::read(source);

        return mano::engine::platform::file::write(target, data.data(),
                                                   data.size());
    } catch (const std::exception &) {
        return false;
    }
}

} // namespace

void extract_android_assets(const char *version) {
    const char *raw_base = SDL_GetBasePath();

    if (raw_base == nullptr) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logAssetExtractFailed, SDL_GetError());

        return;
    }

    const std::string base = raw_base;

    if (assets_current(base, version)) {
        return;
    }

    std::string list;

    try {
        list = mano::engine::platform::file::read_text(
            mano::engine::platform::file::join("assets", "assets.list"));
    } catch (const std::exception &error) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logUnexpectedError, error.what());

        return;
    }

    bool ok = true;
    std::size_t cursor = 0;

    while (cursor < list.size()) {
        std::size_t end = list.find('\n', cursor);

        if (end == std::string::npos) {
            end = list.size();
        }

        std::size_t stop = end;

        if (stop > cursor && list[stop - 1] == '\r') {
            --stop;
        }

        const std::string name = list.substr(cursor, stop - cursor);

        if (!name.empty() && !extract_asset(base, name)) {
            mano::engine::core::log_error(
                mano::engine::i18n::key::logAssetExtractFailed, name.c_str());

            ok = false;
        }

        cursor = end + 1;
    }

    if (ok) {
        write_asset_marker(base, version);
    }
}

} // namespace mano::apps
