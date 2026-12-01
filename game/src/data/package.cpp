#include "mano/game/data/package.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/archive.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"

namespace mano::game::data {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;
using engine::platform::file::native_path;

constexpr int package_version = 1;
constexpr const char *manifest_name = "manifest.json";
constexpr const char *asset_prefix = "assets/";
constexpr std::size_t asset_prefix_length = sizeof("assets/") - 1;

package_result fail(std::string_view key) {
    package_result result;
    result.error = std::string(engine::i18n::tr(key));
    return result;
}

/** A failure whose localized text takes the offending name as `%s`. */
package_result fail_named(std::string_view key, const std::string &name) {
    const std::string format(engine::i18n::tr(key));
    char buffer[512];
    std::snprintf(buffer, sizeof(buffer), format.c_str(), name.c_str());

    package_result result;
    result.error = buffer;
    return result;
}

package_probe_result probe_fail(std::string_view key) {
    package_probe_result result;
    result.error = std::string(engine::i18n::tr(key));
    return result;
}

std::string random_token() {
    std::random_device device;
    return std::to_string(device()) + std::to_string(device());
}

bool ensure_parent(const std::string &file_path) {
    std::error_code error;
    fs::create_directories(native_path(file_path).parent_path(), error);
    return !error;
}

bool is_content_uri(const std::string &path) {
    return path.rfind("content://", 0) == 0;
}

std::string temporary_path(std::string_view prefix) {
    return engine::platform::file::join(engine::platform::pref_directory(),
                                        std::string(prefix) + random_token());
}

bool write_bytes(const std::string &path,
                 const std::vector<std::uint8_t> &bytes) {
    if (!ensure_parent(path)) {
        return false;
    }

    return engine::platform::file::write(path, bytes.data(), bytes.size());
}

std::vector<std::uint8_t> to_bytes(const std::string &text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

bool valid_id(const std::string &id) {
    return engine::platform::archive::safe_relative(id) &&
           id.find('/') == std::string::npos &&
           id.find('\\') == std::string::npos;
}

bool is_entity_asset(const std::string &relative, const std::string &root) {
    return engine::platform::archive::safe_relative(relative) &&
           relative.size() > root.size() && relative.rfind(root, 0) == 0;
}

std::string_view load_package(const std::string &package_path,
                              std::vector<archive_entry> &entries,
                              json &manifest, package_info &info) {
    std::string local = package_path;
    std::string temporary;

    if (is_content_uri(package_path)) {
        temporary = temporary_path(".mano_uri_read_");

        if (!engine::platform::file::copy_stream(package_path, temporary)) {
            engine::platform::file::remove(temporary);
            return engine::i18n::key::packageErrorOpen;
        }

        local = temporary;
    }

    const bool opened = engine::platform::archive::read(local, entries);

    if (!temporary.empty()) {
        engine::platform::file::remove(temporary);
    }

    if (!opened) {
        return engine::i18n::key::packageErrorOpen;
    }

    const auto manifest_entry = std::find_if(
        entries.begin(), entries.end(),
        [](const archive_entry &entry) { return entry.name == manifest_name; });

    if (manifest_entry == entries.end()) {
        return engine::i18n::key::packageErrorFormat;
    }

    try {
        manifest = json::parse(manifest_entry->bytes.begin(),
                               manifest_entry->bytes.end());
    } catch (const std::exception &) {
        return engine::i18n::key::packageErrorFormat;
    }

    if (!manifest.is_object()) {
        return engine::i18n::key::packageErrorFormat;
    }

    const auto version = manifest.find("version");
    const auto kind = manifest.find("kind");
    const auto id = manifest.find("id");
    const auto name = manifest.find("name");
    const auto assets = manifest.find("assets");

    if (version == manifest.end() || !version->is_number_integer() ||
        version->get<int>() != package_version || kind == manifest.end() ||
        !kind->is_string() || id == manifest.end() || !id->is_string() ||
        id->get<std::string>().empty() || name == manifest.end() ||
        !name->is_string() || assets == manifest.end() || !assets->is_array()) {
        return engine::i18n::key::packageErrorFormat;
    }

    for (const json &item : *assets) {
        if (!item.is_string()) {
            return engine::i18n::key::packageErrorFormat;
        }
    }

    const std::string kind_text = kind->get<std::string>();

    if (kind_text == "map") {
        info.kind = package_kind::Map;
    } else if (kind_text == "character") {
        info.kind = package_kind::Character;
    } else {
        return engine::i18n::key::packageErrorFormat;
    }

    info.id = id->get<std::string>();
    info.name = name->get<std::string>();

    if (!valid_id(info.id)) {
        return engine::i18n::key::packageErrorFormat;
    }

    return {};
}

void add_asset(std::vector<std::string> &paths, const std::string &relative) {
    if (relative.empty()) {
        return;
    }

    if (std::find(paths.begin(), paths.end(), relative) == paths.end()) {
        paths.push_back(relative);
    }
}

package_result write_package(const std::string &output_path,
                             const std::string &kind_text,
                             const std::string &id, const std::string &name,
                             const std::vector<std::string> &asset_paths,
                             const store &data) {
    std::vector<archive_entry> entries;
    json listed = json::array();

    for (const std::string &relative : asset_paths) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(data.path(relative));
        } catch (const std::exception &) {
            return fail(engine::i18n::key::packageErrorAsset);
        }

        entries.push_back(
            {std::string(asset_prefix) + relative, std::move(bytes)});

        listed.push_back(relative);
    }

    json manifest;
    manifest["version"] = package_version;
    manifest["kind"] = kind_text;
    manifest["id"] = id;
    manifest["name"] = name;
    manifest["assets"] = std::move(listed);

    entries.insert(entries.begin(),
                   {manifest_name, to_bytes(manifest.dump(4))});

    if (is_content_uri(output_path)) {
        const std::string temporary = temporary_path(".mano_uri_write_");

        const bool written =
            engine::platform::archive::write(temporary, entries) &&
            engine::platform::file::copy_stream(temporary, output_path);

        engine::platform::file::remove(temporary);

        if (!written) {
            return fail(engine::i18n::key::packageErrorSave);
        }

        package_result result;
        result.ok = true;
        return result;
    }

    const fs::path output = native_path(output_path);
    const std::size_t slash = output_path.find_last_of("/\\");

    const std::string parent_text = slash == std::string::npos
                                        ? std::string()
                                        : output_path.substr(0, slash);

    const std::string filename = slash == std::string::npos
                                     ? output_path
                                     : output_path.substr(slash + 1);

    fs::path parent = native_path(parent_text);

    if (parent.empty()) {
        parent = fs::current_path();
    }

    std::error_code error;
    fs::create_directories(parent, error);

    if (error) {
        return fail(engine::i18n::key::packageErrorSave);
    }

    const std::string parent_prefix =
        parent_text.empty() ? std::string() : parent_text + "/";

    const std::string temporary =
        parent_prefix + "." + filename + ".tmp_" + random_token();

    if (!engine::platform::archive::write(temporary, entries)) {
        std::error_code temporary_cleanup;
        fs::remove(native_path(temporary), temporary_cleanup);
        return fail(engine::i18n::key::packageErrorSave);
    }

    const std::string backup =
        parent_prefix + "." + filename + ".bak_" + random_token();

    bool moved_original = false;
    error.clear();

    if (fs::exists(output, error)) {
        fs::rename(output, native_path(backup), error);
        moved_original = !error;
    }

    if (!error) {
        fs::rename(native_path(temporary), output, error);

        if (error && moved_original) {
            std::error_code restore;
            fs::rename(native_path(backup), output, restore);
        }
    }

    if (!error && moved_original) {
        std::error_code backup_cleanup;
        fs::remove(native_path(backup), backup_cleanup);
    }

    std::error_code temporary_cleanup;
    fs::remove(native_path(temporary), temporary_cleanup);

    if (error) {
        return fail(engine::i18n::key::packageErrorSave);
    }

    package_result result;
    result.ok = true;
    return result;
}

package_result export_entity(const store &data, const std::string &root,
                             const std::string &entity_file,
                             const char *kind_text, const std::string &id,
                             const std::string &name,
                             const std::vector<std::string> &extra_assets,
                             const std::string &output_path) {
    std::vector<std::string> asset_paths;
    add_asset(asset_paths, root + entity_file);

    for (const std::string &relative : extra_assets) {
        if (!is_entity_asset(relative, root)) {
            return fail(engine::i18n::key::packageErrorAsset);
        }

        add_asset(asset_paths, relative);
    }

    return write_package(output_path, kind_text, id, name, asset_paths, data);
}

bool entity_present(const store &data, package_kind kind,
                    const std::string &id) {
    const std::string category =
        kind == package_kind::Map ? "maps" : "characters";

    const std::string directory =
        engine::platform::file::join(data.user_dir(), category + "/" + id);

    std::error_code error;

    if (fs::exists(native_path(directory), error) && !error) {
        return true;
    }

    if (kind == package_kind::Map) {
        for (const map &item : data.maps()) {
            if (item.id == id) {
                return true;
            }
        }
    } else {
        for (const character &item : data.characters()) {
            if (item.id == id) {
                return true;
            }
        }
    }

    return false;
}

package_result import_entity(const store &data, const std::string &package_path,
                             bool overwrite, std::string &imported_id,
                             package_kind expected, const char *category,
                             const char *entity_file) {
    std::vector<archive_entry> entries;
    json manifest;
    package_info info;

    const std::string_view error_key =
        load_package(package_path, entries, manifest, info);

    if (!error_key.empty()) {
        return fail(error_key);
    }

    if (info.kind != expected) {
        return fail(engine::i18n::key::packageErrorType);
    }

    const std::string root = std::string(category) + "/" + info.id + "/";
    const json &assets_json = manifest.at("assets");
    std::vector<std::string> asset_paths;
    std::vector<const archive_entry *> payloads;
    payloads.reserve(assets_json.size());

    for (const json &item : assets_json) {
        const std::string relative = item.get<std::string>();

        if (!is_entity_asset(relative, root)) {
            return fail(engine::i18n::key::packageErrorAsset);
        }

        if (std::find(asset_paths.begin(), asset_paths.end(), relative) !=
            asset_paths.end()) {
            continue;
        }

        const std::string entry_name = std::string(asset_prefix) + relative;

        const auto asset = std::find_if(entries.begin(), entries.end(),
                                        [&entry_name](const archive_entry &e) {
                                            return e.name == entry_name;
                                        });

        if (asset == entries.end()) {
            return fail(engine::i18n::key::packageErrorAsset);
        }

        asset_paths.push_back(relative);
        payloads.push_back(&*asset);
    }

    if (std::find(asset_paths.begin(), asset_paths.end(), root + entity_file) ==
        asset_paths.end()) {
        return fail(engine::i18n::key::packageErrorFormat);
    }

    for (const archive_entry &entry : entries) {
        if (entry.name.empty() || entry.name.back() == '/' ||
            entry.name == manifest_name) {
            continue;
        }

        if (entry.name.rfind(asset_prefix, 0) != 0) {
            return fail(engine::i18n::key::packageErrorFormat);
        }

        const std::string relative = entry.name.substr(asset_prefix_length);

        if (std::find(asset_paths.begin(), asset_paths.end(), relative) ==
            asset_paths.end()) {
            return fail(engine::i18n::key::packageErrorFormat);
        }
    }

    const bool name_clash = expected == package_kind::Map
                                ? data.map_name_taken(info.name, info.id)
                                : data.character_name_taken(info.name, info.id);

    if (name_clash) {
        return fail_named(expected == package_kind::Map
                              ? engine::i18n::key::errNameDuplicateMap
                              : engine::i18n::key::errNameDuplicateCharacter,
                          info.name);
    }

    if (entity_present(data, expected, info.id) && !overwrite) {
        return fail(engine::i18n::key::packageErrorConflict);
    }

    const std::string token = random_token();

    const std::string temporary_root =
        engine::platform::file::join(data.user_dir(), ".manoimport_" + token);

    const std::string backup_dir =
        engine::platform::file::join(data.user_dir(), ".manobackup_" + token);

    const std::string entity_root = std::string(category) + "/" + info.id;

    const std::string staged_dir =
        engine::platform::file::join(temporary_root, entity_root);

    const std::string final_dir =
        engine::platform::file::join(data.user_dir(), entity_root);

    bool assembled = engine::platform::file::make_dir(temporary_root);

    for (std::size_t index = 0; assembled && index < asset_paths.size();
         ++index) {
        assembled = write_bytes(
            engine::platform::file::join(temporary_root, asset_paths[index]),
            payloads[index]->bytes);
    }

    if (!assembled) {
        std::error_code error;
        fs::remove_all(native_path(temporary_root), error);
        return fail(engine::i18n::key::packageErrorImport);
    }

    bool committed = true;
    bool moved_original = false;
    std::error_code error;

    if (fs::exists(native_path(final_dir), error) && !error) {
        fs::rename(native_path(final_dir), native_path(backup_dir), error);

        if (error) {
            committed = false;
        } else {
            moved_original = true;
        }
    }

    if (committed) {
        error.clear();
        fs::create_directories(native_path(final_dir).parent_path(), error);
        error.clear();
        fs::rename(native_path(staged_dir), native_path(final_dir), error);

        if (error) {
            committed = false;

            if (moved_original) {
                std::error_code restore;

                fs::rename(native_path(backup_dir), native_path(final_dir),
                           restore);
            }
        }
    }

    if (committed && moved_original) {
        std::error_code cleanup;
        fs::remove_all(native_path(backup_dir), cleanup);
    }

    std::error_code cleanup;
    fs::remove_all(native_path(temporary_root), cleanup);

    if (!committed) {
        return fail(engine::i18n::key::packageErrorImport);
    }

    imported_id = info.id;
    package_result result;
    result.ok = true;
    return result;
}

} // namespace

package_probe_result probe_package(const std::string &package_path) {
    std::vector<archive_entry> entries;
    json manifest;
    package_info info;

    const std::string_view error_key =
        load_package(package_path, entries, manifest, info);

    if (!error_key.empty()) {
        return probe_fail(error_key);
    }

    package_probe_result result;
    result.ok = true;
    result.info = std::move(info);
    return result;
}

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

    return export_entity(data, root, "character.json", "character", target.id,
                         target.name, assets, output_path);
}

package_result import_map(const store &data, const std::string &package_path,
                          bool overwrite, std::string &imported_id) {
    return import_entity(data, package_path, overwrite, imported_id,
                         package_kind::Map, "maps", "map.json");
}

package_result import_character(const store &data,
                                const std::string &package_path, bool overwrite,
                                std::string &imported_id) {
    return import_entity(data, package_path, overwrite, imported_id,
                         package_kind::Character, "characters",
                         "character.json");
}

} // namespace mano::game::data
