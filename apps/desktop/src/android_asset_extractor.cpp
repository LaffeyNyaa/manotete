#include "manotete/apps/android_asset_extractor.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::apps {
namespace {
/// The asset root plus the listed file name to extract.
struct asset_name {
    std::string_view base;
    std::string_view name;
};
} // namespace

struct android_asset_extractor::impl {
    std::string base;
    std::string version;

    /// @return True when the on-disk marker matches the requested version.
    /// @throws std::bad_alloc when reading the marker allocates.
    [[nodiscard]] bool assets_current() const {
        std::string stored;

        try {
            stored = manotete::engine::platform::file::file_io::read_text(
                manotete::engine::platform::file::join(
                    {.directory = base, .name = "assets.version"}));
        } catch (const std::exception &) {
            return false;
        }

        return stored == version;
    }

    /// @throws std::exception when writing the marker fails.
    void write_asset_marker() const {
        manotete::engine::platform::file::file_io::write_text(
            manotete::engine::platform::file::join(
                {.directory = base, .name = "assets.version"}),
            version);
    }

    /// @param asset Asset root and relative name from the asset list.
    /// @return False when a directory or file could not be created or copied.
    /// @throws std::bad_alloc when building the paths allocates.
    [[nodiscard]] static bool extract_asset(const asset_name &asset) {
        const std::string source = manotete::engine::platform::file::join(
            {.directory = "assets", .name = asset.name});

        const std::string target = manotete::engine::platform::file::join({
            .directory = manotete::engine::platform::file::join({
                .directory = asset.base,
                .name = "assets",
            }),
            .name = asset.name,
        });

        const std::size_t slash = target.find_last_of("/\\");

        if (slash != std::string::npos &&
            !manotete::engine::platform::file::file_io::make_dir(
                target.substr(0, slash))) {
            return false;
        }

        try {
            const std::vector<std::uint8_t> data =
                manotete::engine::platform::file::file_io::read(source);

            return manotete::engine::platform::file::file_io::write(
                target, data.data(), data.size());
        } catch (const std::exception &) {
            return false;
        }
    }

    /// @param requested_version Build version stored in `assets.version`.
    /// @throws std::exception when path construction, listing or marker write
    ///         fails outside the caught read/extract paths.
    void extract(std::string_view requested_version) {
        const char *raw_base = SDL_GetBasePath();

        if (raw_base == nullptr) {
            manotete::engine::core::log_error(
                manotete::engine::i18n::key::logAssetExtractFailed,
                SDL_GetError());

            return;
        }

        base = raw_base;
        version = requested_version;

        if (assets_current()) {
            return;
        }

        std::string list;

        try {
            list = manotete::engine::platform::file::file_io::read_text(
                manotete::engine::platform::file::join(
                    {.directory = "assets", .name = "assets.list"}));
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

            if (stop > cursor && list.at(stop - 1) == '\r') {
                --stop;
            }

            const std::string name = list.substr(cursor, stop - cursor);

            if (!name.empty() && !extract_asset({.base = base, .name = name})) {
                manotete::engine::core::log_error(
                    manotete::engine::i18n::key::logAssetExtractFailed, name);

                ok = false;
            }

            cursor = end + 1;
        }

        if (ok) {
            write_asset_marker();
        }
    }
};

android_asset_extractor::android_asset_extractor()
    : impl_(std::make_unique<impl>()) {}

android_asset_extractor::~android_asset_extractor() = default;

void android_asset_extractor::extract(std::string_view version) {
    impl_->extract(version);
}
} // namespace manotete::apps
