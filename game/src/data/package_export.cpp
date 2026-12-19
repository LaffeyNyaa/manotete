#include <algorithm>
#include <cstdint>
#include <exception>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_shared.h"

namespace manotete::game::data {
namespace {
using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;

void add_asset(std::vector<std::string> &paths, const std::string &relative) {
    if (relative.empty()) {
        return;
    }

    if (std::ranges::find(paths, relative) == paths.end()) {
        paths.push_back(relative);
    }
}

std::vector<std::uint8_t> to_bytes(const std::string &text) {
    return {text.begin(), text.end()};
}

package_result success() {
    package_result result;
    result.ok = true;
    return result;
}

/// What a package says about itself in its manifest: kind, entity id and
/// display name. Bundled because three plain strings in a row are one
/// transposition away from a package that imports as something else.
struct package_identity {
    std::string kind_text;
    std::string id;
    std::string name;
};

package_result write_package(const std::string &output_path,
                             const package_identity &identity,
                             const std::vector<std::string> &asset_paths,
                             const store &data) {
    std::vector<archive_entry> entries;
    json listed = json::array();

    for (const std::string &relative : asset_paths) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(data.path(relative));
        } catch (const std::exception &) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        entries.push_back({
            .name = std::string(package_detail::asset_prefix) + relative,
            .bytes = std::move(bytes),
        });

        listed.push_back(relative);
    }

    json manifest;
    manifest.update({{"version", package_detail::version}});
    manifest.update({{"kind", identity.kind_text}});
    manifest.update({{"id", identity.id}});
    manifest.update({{"name", identity.name}});
    manifest.update({{"assets", std::move(listed)}});

    entries.insert(entries.begin(),
                   {
                       .name = std::string(package_detail::manifest_name),
                       .bytes = to_bytes(manifest.dump(4)),
                   });

    if (engine::platform::file::is_content_uri(output_path)) {
        const std::string temporary =
            package_detail::temporary_path(".manotete_uri_write_");

        const bool written =
            engine::platform::archive::write(temporary, entries) &&
            engine::platform::file::copy_stream(
                {.source = temporary, .destination = output_path});

        engine::platform::file::remove(temporary);

        return written
                   ? success()
                   : package_detail::fail(engine::i18n::key::packageErrorSave);
    }

    if (!package_detail::ensure_parent(output_path)) {
        return package_detail::fail(engine::i18n::key::packageErrorSave);
    }

    const std::string temporary =
        engine::platform::file::temp_path(output_path);

    if (!engine::platform::archive::write(temporary, entries)) {
        engine::platform::file::remove(temporary);
        return package_detail::fail(engine::i18n::key::packageErrorSave);
    }

    if (!engine::platform::file::rename(
            {.source = temporary, .destination = output_path})) {
        engine::platform::file::remove(temporary);
        return package_detail::fail(engine::i18n::key::packageErrorSave);
    }

    return success();
}

package_result export_entity(const store &data, const std::string &root,
                             const std::string &entity_file,
                             std::string_view kind_text, const std::string &id,
                             const std::string &name,
                             const std::vector<std::string> &extra_assets,
                             const std::string &output_path) {
    std::vector<std::string> asset_paths;
    add_asset(asset_paths, root + entity_file);

    for (const std::string &relative : extra_assets) {
        if (!package_detail::is_entity_asset(relative, root)) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        add_asset(asset_paths, relative);
    }

    return write_package(
        output_path,
        {.kind_text = std::string(kind_text), .id = id, .name = name},
        asset_paths, data);
}
} // namespace

package_result export_map(const store &data, const map &target,
                          const std::string &output_path) {
    const std::string root = "maps/" + target.id + "/";
    std::vector<std::string> assets;
    add_asset(assets, target.thumbnail);

    for (const scene &item : target.scenes) {
        add_asset(assets, item.image);
    }

    for (const music_track &item : target.musics) {
        add_asset(assets, item.rel);
    }

    return export_entity(data, root, "map.json", "map", target.id, target.name,
                         assets, output_path);
}

package_result export_character(const store &data, const character &target,
                                const std::string &output_path) {
    const std::string root = "characters/" + target.id + "/";
    std::vector<std::string> assets;
    add_asset(assets, target.voice);

    for (const expression &item : target.expressions) {
        add_asset(assets, item.sprite);
    }

    for (const preset &item : target.presets) {
        add_asset(assets, item.voice);
    }

    return export_entity(data, root, "character.json", "character", target.id,
                         target.name, assets, output_path);
}
} // namespace manotete::game::data
