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

/// Where a tree walk stands: the directory it scans and the relative prefix
/// its entries carry. Bundled so the two paths cannot trade places.
struct tree_walk {
    std::string directory;
    std::string base;
};

/// Lists every file under the script's folder, depth first over the sorted
/// entries, so the package layout is one deterministic tree.
void collect_tree(const tree_walk &walk, std::vector<std::string> &out) {
    for (const std::string &entry :
         engine::platform::file::entries(walk.directory)) {
        const std::string child = engine::platform::file::join(
            {.directory = walk.directory, .name = entry});

        std::string relative = walk.base;

        if (!relative.empty()) {
            relative += '/';
        }

        relative += entry;

        if (engine::platform::file::is_directory(child)) {
            collect_tree({.directory = child, .base = relative}, out);
        } else {
            out.push_back(std::move(relative));
        }
    }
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
    // The package is the script's own folder tree, snapshot sidecars included;
    // a receiving device then plays the script from its embedded snapshot
    // without importing anything into its own library.
    const std::string script_root = data.path("scripts/" + script.id);

    std::vector<std::string> relatives;
    collect_tree({.directory = script_root, .base = ""}, relatives);

    bool has_document = false;
    std::vector<engine::platform::archive::entry> entries;

    for (const std::string &relative : relatives) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(engine::platform::file::join(
                {.directory = script_root, .name = relative}));
        } catch (const std::exception &) {
            return fail(engine::i18n::key::scriptErrorAsset);
        }

        if (relative == "script.json") {
            has_document = true;
        }

        entries.push_back({
            .name = std::string(data_prefix) + "scripts/" + script.id + "/" +
                    relative,
            .bytes = std::move(bytes),
        });
    }

    if (!has_document) {
        // A script never saved carries no stored document yet; the manifest's
        // copy stands in so the import still lands a usable one.
        const std::string stored = script_to_json(script).dump(4);

        entries.push_back({
            .name = std::string(data_prefix) + "scripts/" + script.id +
                    "/script.json",
            .bytes = std::vector<std::uint8_t>(stored.begin(), stored.end()),
        });
    }

    json manifest;
    manifest.update({{"version", package_version}});
    manifest.update({{"script", script_to_json(script)}});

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
