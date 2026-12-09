#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_shared.h"

namespace manotete::game::data {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;

void remove_silently(const std::string &path) {
    std::error_code error;
    fs::remove_all(engine::platform::file::native_path(path), error);
}

bool write_bytes(const std::string &path,
                 const std::vector<std::uint8_t> &bytes) {
    if (!package_detail::ensure_parent(path)) {
        return false;
    }

    return engine::platform::file::write(path, bytes.data(), bytes.size());
}

/** Points every stored asset path of an entity document at the destination
    folder and stamps the document's id and name with the display name. */
bool rewrite_entity_document(json &document, package_kind kind,
                             const std::string &from_prefix,
                             const std::string &to_prefix,
                             const std::string &destination) {
    if (!document.is_object()) {
        return false;
    }

    document["id"] = destination;
    document["name"] = destination;

    if (kind == package_kind::Character) {
        if (const auto voice = document.find("voice");
            voice != document.end() && voice->is_string()) {
            *voice = rewrite_path_prefix(voice->get<std::string>(), from_prefix,
                                         to_prefix);
        }

        if (const auto list = document.find("expressions");
            list != document.end() && list->is_array()) {
            for (json &item : *list) {
                if (!item.is_object()) {
                    continue;
                }

                const auto sprite = item.find("sprite");

                if (sprite != item.end() && sprite->is_string()) {
                    *sprite = rewrite_path_prefix(sprite->get<std::string>(),
                                                  from_prefix, to_prefix);
                }
            }
        }

        if (const auto list = document.find("presets");
            list != document.end() && list->is_array()) {
            for (json &item : *list) {
                if (!item.is_object()) {
                    continue;
                }

                const auto voice = item.find("voice");

                if (voice != item.end() && voice->is_string()) {
                    *voice = rewrite_path_prefix(voice->get<std::string>(),
                                                 from_prefix, to_prefix);
                }
            }
        }

        return true;
    }

    if (const auto thumbnail = document.find("thumbnail");
        thumbnail != document.end() && thumbnail->is_string()) {
        *thumbnail = rewrite_path_prefix(thumbnail->get<std::string>(),
                                         from_prefix, to_prefix);
    }

    if (const auto scenes = document.find("scenes");
        scenes != document.end() && scenes->is_array()) {
        for (json &item : *scenes) {
            if (!item.is_object()) {
                continue;
            }

            const auto image = item.find("image");

            if (image != item.end() && image->is_string()) {
                *image = rewrite_path_prefix(image->get<std::string>(),
                                             from_prefix, to_prefix);
            }
        }
    }

    if (const auto musics = document.find("musics");
        musics != document.end() && musics->is_array()) {
        for (json &item : *musics) {
            if (!item.is_object()) {
                continue;
            }

            const auto rel = item.find("rel");

            if (rel != item.end() && rel->is_string()) {
                *rel = rewrite_path_prefix(rel->get<std::string>(), from_prefix,
                                           to_prefix);
            }
        }
    }

    return true;
}

bool entity_present(const store &data, package_kind kind,
                    const std::string &id) {
    const std::string category =
        kind == package_kind::Map ? "maps" : "characters";

    const std::string directory =
        engine::platform::file::join(data.user_dir(), category + "/" + id);

    if (engine::platform::file::exists(directory) ||
        engine::platform::file::is_directory(directory)) {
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

    const std::string error =
        package_detail::load_package(package_path, entries, manifest, info);

    if (!error.empty()) {
        package_result result;
        result.error = error;
        return result;
    }

    if (info.kind != expected) {
        return package_detail::fail(engine::i18n::key::packageErrorType);
    }

    const std::string from_root =
        std::string(category) + "/" + info.source_id + "/";

    const std::string to_root = std::string(category) + "/" + info.id + "/";

    const std::string entity_relative = from_root + entity_file;
    const std::string staged_entity = to_root + entity_file;

    const json &assets_json = manifest.at("assets");

    std::vector<std::string> originals;
    std::vector<std::string> staged_paths;
    std::vector<const archive_entry *> payloads;
    payloads.reserve(assets_json.size());

    for (const json &item : assets_json) {
        const std::string relative = item.get<std::string>();

        if (!package_detail::is_entity_asset(relative, from_root)) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        if (std::find(originals.begin(), originals.end(), relative) !=
            originals.end()) {
            continue;
        }

        const std::string entry_name =
            std::string(package_detail::asset_prefix) + relative;

        const auto asset = std::find_if(entries.begin(), entries.end(),
                                        [&entry_name](const archive_entry &e) {
                                            return e.name == entry_name;
                                        });

        if (asset == entries.end()) {
            return package_detail::fail(engine::i18n::key::packageErrorAsset);
        }

        originals.push_back(relative);
        staged_paths.push_back(to_root + relative.substr(from_root.size()));
        payloads.push_back(&*asset);
    }

    if (std::find(originals.begin(), originals.end(), entity_relative) ==
        originals.end()) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    for (const archive_entry &entry : entries) {
        if (entry.name.empty() || entry.name.back() == '/' ||
            entry.name == package_detail::manifest_name) {
            continue;
        }

        if (entry.name.rfind(package_detail::asset_prefix, 0) != 0) {
            return package_detail::fail(engine::i18n::key::packageErrorFormat);
        }

        const std::string relative =
            entry.name.substr(package_detail::asset_prefix.size());

        if (std::find(originals.begin(), originals.end(), relative) ==
            originals.end()) {
            return package_detail::fail(engine::i18n::key::packageErrorFormat);
        }
    }

    std::vector<std::vector<std::uint8_t>> written;
    written.reserve(payloads.size());

    for (std::size_t index = 0; index < payloads.size(); ++index) {
        std::vector<std::uint8_t> bytes = payloads[index]->bytes;

        if (staged_paths[index] == staged_entity) {
            json document;

            try {
                document = json::parse(bytes.begin(), bytes.end());
            } catch (const std::exception &) {
                return package_detail::fail(
                    engine::i18n::key::packageErrorFormat);
            }

            if (!rewrite_entity_document(document, expected, from_root, to_root,
                                         info.id)) {
                return package_detail::fail(
                    engine::i18n::key::packageErrorFormat);
            }

            const std::string text = document.dump(4);
            bytes.assign(text.begin(), text.end());
        }

        written.push_back(std::move(bytes));
    }

    const bool name_clash = expected == package_kind::Map
                                ? data.map_name_taken(info.id, info.id)
                                : data.character_name_taken(info.id, info.id);

    if (name_clash) {
        return package_detail::fail_named(
            expected == package_kind::Map
                ? engine::i18n::key::errNameDuplicateMap
                : engine::i18n::key::errNameDuplicateCharacter,
            info.name);
    }

    if (entity_present(data, expected, info.id) && !overwrite) {
        return package_detail::fail(engine::i18n::key::packageErrorConflict);
    }

    const std::string token = engine::platform::file::random_token(16);

    const std::string temporary_root = engine::platform::file::join(
        data.user_dir(), ".manoteteimport_" + token);

    const std::string backup_dir = engine::platform::file::join(
        data.user_dir(), ".manotetebackup_" + token);

    const std::string destination_root = std::string(category) + "/" + info.id;

    const std::string staged_dir =
        engine::platform::file::join(temporary_root, destination_root);

    const std::string final_dir =
        engine::platform::file::join(data.user_dir(), destination_root);

    bool assembled = engine::platform::file::make_dir(temporary_root);

    for (std::size_t index = 0; assembled && index < staged_paths.size();
         ++index) {
        assembled = write_bytes(
            engine::platform::file::join(temporary_root, staged_paths[index]),
            written[index]);
    }

    if (!assembled) {
        remove_silently(temporary_root);
        return package_detail::fail(engine::i18n::key::packageErrorImport);
    }

    bool committed = true;
    bool moved_original = false;

    if (engine::platform::file::is_directory(final_dir)) {
        moved_original = engine::platform::file::rename(final_dir, backup_dir);

        if (!moved_original) {
            remove_silently(temporary_root);
            return package_detail::fail(engine::i18n::key::packageErrorImport);
        }
    }

    const std::string category_dir =
        engine::platform::file::join(data.user_dir(), category);

    const bool prepared = engine::platform::file::is_directory(category_dir) ||
                          engine::platform::file::make_dir(category_dir);

    if (!prepared || !engine::platform::file::rename(staged_dir, final_dir)) {
        committed = false;

        if (moved_original) {
            engine::platform::file::rename(backup_dir, final_dir);
        }
    }

    if (committed && moved_original) {
        remove_silently(backup_dir);
    }

    remove_silently(temporary_root);

    if (!committed) {
        return package_detail::fail(engine::i18n::key::packageErrorImport);
    }

    imported_id = info.id;

    package_result result;
    result.ok = true;
    return result;
}

} // namespace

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

} // namespace manotete::game::data
