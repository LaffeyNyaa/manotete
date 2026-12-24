#include "manotete/game/data/package.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package_shared.h"

namespace manotete::game::data {
namespace {
namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;
using engine::platform::file::file_io;

bool valid_id(const std::string &id) {
    return engine::platform::archive::archive_io::safe_relative(id) &&
           id.find('/') == std::string::npos &&
           id.find('\\') == std::string::npos;
}
} // namespace

package_result package_detail::fail(std::string_view key) {
    package_result result;
    result.error = std::string(engine::i18n::tr(key));
    return result;
}

package_result package_detail::fail_named(std::string_view key,
                                          const std::string &name) {
    package_result result;
    result.error = engine::i18n::format(key, name.c_str());
    return result;
}

bool package_detail::ensure_parent(const std::string &file_path) {
    const fs::path path = file_io::native_path(file_path);

    const fs::path parent =
        path.has_parent_path() ? path.parent_path() : fs::current_path();

    std::error_code error;
    fs::create_directories(parent, error);
    return !error;
}

std::string package_detail::temporary_path(std::string_view prefix) {
    return engine::platform::file::join({
        .directory = engine::platform::paths::pref_directory(),
        .name = std::string(prefix) +
                engine::platform::file::file_io::random_token(16),
    });
}

std::string package_detail::load_package(const std::string &package_path,
                                         std::vector<archive_entry> &entries,
                                         json &manifest, package_info &info) {
    std::string local = package_path;
    std::string temporary;

    if (engine::platform::file::file_io::is_content_uri(package_path)) {
        temporary = package_detail::temporary_path(".manotete_uri_read_");

        if (!engine::platform::file::file_io::copy_stream(
                {.source = package_path, .destination = temporary})) {
            engine::platform::file::file_io::remove(temporary);

            return std::string(
                engine::i18n::tr(engine::i18n::key::packageErrorOpen));
        }

        local = temporary;
    }

    const bool opened =
        engine::platform::archive::archive_io::read(local, entries);

    if (!temporary.empty()) {
        engine::platform::file::file_io::remove(temporary);
    }

    if (!opened) {
        return std::string(
            engine::i18n::tr(engine::i18n::key::packageErrorOpen));
    }

    const auto manifest_entry =
        std::ranges::find_if(entries, [](const archive_entry &entry) {
            return entry.name == manifest_name;
        });

    if (manifest_entry == entries.end()) {
        return std::string(
            engine::i18n::tr(engine::i18n::key::packageErrorFormat));
    }

    try {
        manifest = json::parse(manifest_entry->bytes.begin(),
                               manifest_entry->bytes.end());
    } catch (const std::exception &) {
        return std::string(
            engine::i18n::tr(engine::i18n::key::packageErrorFormat));
    }

    const auto format_error = [] {
        return std::string(
            engine::i18n::tr(engine::i18n::key::packageErrorFormat));
    };

    if (!manifest.is_object()) {
        return format_error();
    }

    const auto version_field = manifest.find("version");
    const auto kind = manifest.find("kind");
    const auto id = manifest.find("id");
    const auto name = manifest.find("name");
    const auto assets = manifest.find("assets");

    if (version_field == manifest.end() ||
        !version_field->is_number_integer() ||
        version_field->get<int>() != version || kind == manifest.end() ||
        !kind->is_string() || id == manifest.end() || !id->is_string() ||
        id->get<std::string>().empty() || name == manifest.end() ||
        !name->is_string() || assets == manifest.end() || !assets->is_array()) {
        return format_error();
    }

    for (const json &item : *assets) {
        if (!item.is_string()) {
            return format_error();
        }
    }

    const std::string kind_text = kind->get<std::string>();

    if (kind_text == "map") {
        info.kind = package_kind::Map;
    } else if (kind_text == "character") {
        info.kind = package_kind::Character;
    } else {
        return format_error();
    }

    info.source_id = id->get<std::string>();

    if (!valid_id(info.source_id)) {
        return format_error();
    }

    const std::string destination = name_trim(name->get<std::string>());

    if (destination.empty()) {
        return format_error();
    }

    if (!name_usable(destination)) {
        return std::string(engine::i18n::format(
            engine::i18n::key::packageErrorName, destination.c_str()));
    }

    info.id = destination;
    info.name = destination;
    return {};
}

package_probe_result
package_ops::probe_package(const std::string &package_path) {
    std::vector<archive_entry> entries;
    json manifest;
    package_info info;

    const std::string error =
        package_detail::load_package(package_path, entries, manifest, info);

    package_probe_result result;

    if (!error.empty()) {
        result.error = error;
        return result;
    }

    result.ok = true;
    result.info = std::move(info);
    return result;
}
} // namespace manotete::game::data
