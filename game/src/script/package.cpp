#include "manotete/game/script/package.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {
namespace fs = std::filesystem;

using engine::platform::file::native_path;

bool ensure_parent(const std::string &file_path) {
    std::error_code error;
    fs::create_directories(native_path(file_path).parent_path(), error);
    return !error;
}
} // namespace

package_result fail(std::string_view key) {
    package_result result;
    result.error = std::string(engine::i18n::tr(key));
    return result;
}

/// Fills the single `{}` of a localized message with an entity name.
package_result fail_named(std::string_view key, const std::string &name) {
    package_result result;
    result.error = engine::i18n::format(key, name.c_str());
    return result;
}

bool write_bytes(const std::string &path,
                 const std::vector<std::uint8_t> &bytes) {
    if (!ensure_parent(path)) {
        return false;
    }

    try {
        engine::platform::file::write_atomic(path, bytes.data(), bytes.size());
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

package_result export_script(const data::store &data,
                             const data::script_document &script,
                             const std::string &output_path) {
    const std::vector<std::string> assets = data::script_assets(script, data);

    std::vector<engine::platform::archive::entry> entries;
    json asset_list = json::array();

    for (const std::string &relative : assets) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(data.path(relative));
        } catch (const std::exception &) {
            return fail(engine::i18n::key::scriptErrorAsset);
        }

        entries.push_back({
            .name = std::string(asset_prefix) + relative,
            .bytes = std::move(bytes),
        });

        asset_list.push_back(relative);
    }

    json manifest;
    manifest.update({{"version", package_version}});
    manifest.update({{"script", script_to_json(script)}});
    manifest.update({{"map", map_to_json(find_map(data, script.map_id))}});
    manifest.update({{"assets", std::move(asset_list)}});

    const std::string manifest_text = manifest.dump(4);

    std::vector<engine::platform::archive::entry> package_entries;

    package_entries.push_back({
        .name = std::string(manifest_name),
        .bytes = std::vector<std::uint8_t>(manifest_text.begin(),
                                           manifest_text.end()),
    });

    for (engine::platform::archive::entry &entry : entries) {
        package_entries.push_back(std::move(entry));
    }

    if (engine::platform::file::is_content_uri(output_path)) {
        const std::string temporary = engine::platform::file::join({
            .directory = data.user_dir(),
            .name = ".manotete_uri_write_" +
                    engine::platform::file::random_token(16),
        });

        const bool written =
            engine::platform::archive::write(temporary, package_entries) &&
            engine::platform::file::copy_stream(
                {.source = temporary, .destination = output_path});

        engine::platform::file::remove(temporary);

        if (!written) {
            return fail(engine::i18n::key::scriptErrorSave);
        }

        package_result result;
        result.ok = true;
        return result;
    }

    const fs::path output = native_path(output_path);
    std::error_code error;
    fs::create_directories(output.parent_path(), error);

    // Staged next to the target and renamed over it, so an interrupted write
    // keeps the previous package instead of truncating it.
    const std::string temporary =
        engine::platform::file::temp_path(output_path);

    if (!engine::platform::archive::write(temporary, package_entries)) {
        engine::platform::file::remove(temporary);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    if (!engine::platform::file::rename(
            {.source = temporary, .destination = output_path})) {
        engine::platform::file::remove(temporary);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    package_result result;
    result.ok = true;
    return result;
}
} // namespace manotete::game::script
