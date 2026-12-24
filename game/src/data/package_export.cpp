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

std::vector<std::uint8_t> to_bytes(const std::string &text) {
    return {text.begin(), text.end()};
}

package_result success() {
    package_result result;
    result.ok = true;
    return result;
}

struct package_identity {
    std::string kind_text;
    std::string id;
    std::string name;
};

struct package_export_io {
    static void add_asset(std::vector<std::string> &paths,
                          const std::string &relative) {
        if (relative.empty()) {
            return;
        }

        if (std::ranges::find(paths, relative) == paths.end()) {
            paths.push_back(relative);
        }
    }

    static package_result write_package(
        const std::string &output_path, const package_identity &identity,
        const std::vector<std::string> &asset_paths, const store &data) {
        std::vector<archive_entry> entries;
        json listed = json::array();

        for (const std::string &relative : asset_paths) {
            std::vector<std::uint8_t> bytes;

            try {
                bytes =
                    engine::platform::file::file_io::read(data.path(relative));
            } catch (const std::exception &) {
                return package_detail::fail(
                    engine::i18n::key::packageErrorAsset);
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

        if (engine::platform::file::file_io::is_content_uri(output_path)) {
            const std::string temporary =
                package_detail::temporary_path(".manotete_uri_write_");

            const bool written =
                engine::platform::archive::archive_io::write(temporary,
                                                             entries) &&
                engine::platform::file::file_io::copy_stream(
                    {.source = temporary, .destination = output_path});

            engine::platform::file::file_io::remove(temporary);

            return written ? success()
                           : package_detail::fail(
                                 engine::i18n::key::packageErrorSave);
        }

        if (!package_detail::ensure_parent(output_path)) {
            return package_detail::fail(engine::i18n::key::packageErrorSave);
        }

        const std::string temporary =
            engine::platform::file::file_io::temp_path(output_path);

        if (!engine::platform::archive::archive_io::write(temporary, entries)) {
            engine::platform::file::file_io::remove(temporary);
            return package_detail::fail(engine::i18n::key::packageErrorSave);
        }

        if (!engine::platform::file::file_io::rename(
                {.source = temporary, .destination = output_path})) {
            engine::platform::file::file_io::remove(temporary);
            return package_detail::fail(engine::i18n::key::packageErrorSave);
        }

        return success();
    }
};

package_result export_entity(const store &data, const std::string &root,
                             const std::string &entity_file,
                             std::string_view kind_text, const std::string &id,
                             const std::string &name,
                             const std::vector<std::string> &extra_assets,
                             const std::string &output_path) {
    std::vector<std::string> asset_paths;
    package_export_io::add_asset(asset_paths, root + entity_file);

    for (const std::string &relative : extra_assets) {
        if (!package_detail::is_entity_asset(relative, root)) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        package_export_io::add_asset(asset_paths, relative);
    }

    return package_export_io::write_package(
        output_path,
        {.kind_text = std::string(kind_text), .id = id, .name = name},
        asset_paths, data);
}
} // namespace

package_result package_ops::export_map(const store &data, const map &target,
                                       const std::string &output_path) {
    const std::string root = "maps/" + target.id + "/";
    std::vector<std::string> assets;
    package_export_io::add_asset(assets, target.thumbnail);

    for (const scene &item : target.scenes) {
        package_export_io::add_asset(assets, item.image);
    }

    for (const music_track &item : target.musics) {
        package_export_io::add_asset(assets, item.rel);
    }

    return export_entity(data, root, "map.json", "map", target.id, target.name,
                         assets, output_path);
}

package_result package_ops::export_character(const store &data,
                                             const character &target,
                                             const std::string &output_path) {
    const std::string root = "characters/" + target.id + "/";
    std::vector<std::string> assets;
    package_export_io::add_asset(assets, target.voice);

    for (const expression &item : target.expressions) {
        package_export_io::add_asset(assets, item.sprite);
    }

    for (const preset &item : target.presets) {
        package_export_io::add_asset(assets, item.voice);
    }

    return export_entity(data, root, "character.json", "character", target.id,
                         target.name, assets, output_path);
}
} // namespace manotete::game::data
