#include "manotete/game/data/package_exporter.h"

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
#include "manotete/game/data/package_shared.h"

namespace manotete::game::data::detail {
struct package_exporter::impl {
    /// The manifest identity of the package being written; bundled so a kind,
    /// an id and a name can never trade places.
    struct identity {
        std::string kind_text;
        std::string id;
        std::string name;
    };

    static std::vector<std::uint8_t> to_bytes(const std::string &text);

    static package_result success();

    static void add_asset(std::vector<std::string> &paths,
                          const std::string &relative);

    static package_result
    write_package(const std::string &output_path, const identity &who,
                  const std::vector<std::string> &asset_paths,
                  const store &data);
};

std::vector<std::uint8_t>
package_exporter::impl::to_bytes(const std::string &text) {
    return {text.begin(), text.end()};
}

package_result package_exporter::impl::success() {
    package_result result;
    result.ok = true;
    return result;
}

void package_exporter::impl::add_asset(std::vector<std::string> &paths,
                                       const std::string &relative) {
    if (relative.empty()) {
        return;
    }

    if (std::ranges::find(paths, relative) == paths.end()) {
        paths.push_back(relative);
    }
}

package_result package_exporter::impl::write_package(
    const std::string &output_path, const identity &who,
    const std::vector<std::string> &asset_paths, const store &data) {
    std::vector<engine::platform::archive::entry> entries;
    nlohmann::ordered_json listed = nlohmann::ordered_json::array();

    for (const std::string &relative : asset_paths) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::file_io::read(data.path(relative));
        } catch (const std::exception &) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        entries.push_back({
            .name = std::string(package_detail::asset_prefix) + relative,
            .bytes = std::move(bytes),
        });

        listed.push_back(relative);
    }

    nlohmann::ordered_json manifest;
    manifest.update({{"version", package_detail::version}});
    manifest.update({{"kind", who.kind_text}});
    manifest.update({{"id", who.id}});
    manifest.update({{"name", who.name}});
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
            engine::platform::archive::archive_io::write(temporary, entries) &&
            engine::platform::file::file_io::copy_stream(
                {.source = temporary, .destination = output_path});

        engine::platform::file::file_io::remove(temporary);

        return written
                   ? success()
                   : package_detail::fail(engine::i18n::key::packageErrorSave);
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

package_result package_exporter::write_entity(
    const store &data, const std::string &root, const std::string &entity_file,
    std::string_view kind_text, const std::string &id, const std::string &name,
    const std::vector<std::string> &extra_assets,
    const std::string &output_path) {
    std::vector<std::string> asset_paths;
    impl::add_asset(asset_paths, root + entity_file);

    for (const std::string &relative : extra_assets) {
        if (relative.empty()) {
            continue;
        }

        if (!package_detail::is_entity_asset(relative, root)) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        impl::add_asset(asset_paths, relative);
    }

    return impl::write_package(
        output_path,
        {.kind_text = std::string(kind_text), .id = id, .name = name},
        asset_paths, data);
}
} // namespace manotete::game::data::detail
