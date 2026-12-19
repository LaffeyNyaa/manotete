#include "manotete/apps/android_assets.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::apps {
namespace {
bool assets_current(std::string_view base, std::string_view version) {
    std::string stored;

    try {
        stored = manotete::engine::platform::file::read_text(
            manotete::engine::platform::file::join({base, "assets.version"}));
    } catch (const std::exception &) {
        return false;
    }

    return stored == version;
}

void write_asset_marker(std::string_view base, std::string_view version) {
    manotete::engine::platform::file::write_text(
        manotete::engine::platform::file::join({base, "assets.version"}),
        version);
}

bool extract_asset(std::string_view base, std::string_view name) {
    const std::string source =
        manotete::engine::platform::file::join({"assets", name});

    const std::string target = manotete::engine::platform::file::join(
        {manotete::engine::platform::file::join({base, "assets"}), name});

    const std::size_t slash = target.find_last_of("/\\");

    if (slash != std::string::npos &&
        !manotete::engine::platform::file::make_dir(target.substr(0, slash))) {
        return false;
    }

    try {
        const std::vector<std::uint8_t> data =
            manotete::engine::platform::file::read(source);

        return manotete::engine::platform::file::write(target, data.data(),
                                                       data.size());
    } catch (const std::exception &) {
        return false;
    }
}
} // namespace

void extract_android_assets(std::string_view version) {
    const char *raw_base = SDL_GetBasePath();

    if (raw_base == nullptr) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logAssetExtractFailed, SDL_GetError());

        return;
    }

    const std::string base = raw_base;

    if (assets_current(base, version)) {
        return;
    }

    std::string list;

    try {
        list = manotete::engine::platform::file::read_text(
            manotete::engine::platform::file::join({"assets", "assets.list"}));
    } catch (const std::exception &error) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logUnexpectedError, error.what());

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
            manotete::engine::core::log_error(
                manotete::engine::i18n::key::logAssetExtractFailed, name);

            ok = false;
        }

        cursor = end + 1;
    }

    if (ok) {
        write_asset_marker(base, version);
    }
}
} // namespace manotete::apps
