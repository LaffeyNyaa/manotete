#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/bytes.h"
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

bool write_bytes(const std::string &path, engine::core::const_byte_span bytes) {
    if (!package_detail::ensure_parent(path)) {
        return false;
    }

    return engine::platform::file::write(path, bytes.data(), bytes.size());
}

/// Re-points one stored string field at the destination folder.
void rewrite_field(json &container, std::string_view key,
                   const path_prefix_pair &prefixes) {
    const auto found = container.find(key);

    if (found != container.end() && found->is_string()) {
        *found = rewrite_path_prefix(found->get<std::string>(), prefixes);
    }
}

/// The array to walk and the field to re-point inside it: bundled because one
/// key passed for the other would silently rewrite the wrong entries.
struct list_retarget {
    std::string_view list_key;
    std::string_view field_key;
};

/// Re-points the given field of every object in one array.
void rewrite_list_field(json &document, const list_retarget &target,
                        const path_prefix_pair &prefixes) {
    const auto list = document.find(target.list_key);

    if (list == document.end() || !list->is_array()) {
        return;
    }

    for (json &item : *list) {
        if (item.is_object()) {
            rewrite_field(item, target.field_key, prefixes);
        }
    }
}

/// Points every stored asset path of an entity document at the destination
/// folder and stamps the document's id and name with the display name.
bool rewrite_entity_document(json &document, package_kind kind,
                             const path_prefix_pair &prefixes,
                             const std::string &destination) {
    if (!document.is_object()) {
        return false;
    }

    document.update({{"id", destination}});
    document.update({{"name", destination}});

    if (kind == package_kind::Character) {
        rewrite_field(document, "voice", prefixes);

        rewrite_list_field(document,
                           {.list_key = "expressions", .field_key = "sprite"},
                           prefixes);

        rewrite_list_field(
            document, {.list_key = "presets", .field_key = "voice"}, prefixes);

        return true;
    }

    rewrite_field(document, "thumbnail", prefixes);

    rewrite_list_field(document, {.list_key = "scenes", .field_key = "image"},
                       prefixes);

    rewrite_list_field(document, {.list_key = "musics", .field_key = "rel"},
                       prefixes);

    return true;
}

bool entity_present(const store &data, package_kind kind,
                    const std::string &id) {
    const std::string_view category =
        kind == package_kind::Map ? "maps" : "characters";

    const std::string directory = engine::platform::file::join({
        .directory = data.user_dir(),
        .name = std::string(category) + "/" + id,
    });

    if (engine::platform::file::exists(directory) ||
        engine::platform::file::is_directory(directory)) {
        return true;
    }

    if (kind == package_kind::Map) {
        return std::ranges::find(data.maps(), id, &map::id) !=
               data.maps().end();
    }

    return std::ranges::find(data.characters(), id, &character::id) !=
           data.characters().end();
}

/// Where one entity kind lives in the library: its category folder and the
/// document inside it. Bundled because two adjacent C strings transpose into an
/// import that stages the document under the other kind's folder.
struct entity_slot {
    std::string_view category;
    std::string_view entity_file;
};

/// The staged asset set bundled with the roots that produced it: the three
/// parallel vectors and the two prefixes cannot transpose by accident.
struct staging_plan {
    std::string from_root;
    std::string to_root;
    std::vector<std::string> originals;
    std::vector<std::string> staged_paths;
    std::vector<const archive_entry *> payloads;
};

/// Pairs every declared asset with its archive payload and staged path;
/// false means a declared asset is unusable or absent.
bool stage_asset_plan(const std::vector<archive_entry> &entries,
                      const json &assets_json, staging_plan &plan) {
    plan.payloads.reserve(assets_json.size());

    for (const json &item : assets_json) {
        const std::string relative = item.get<std::string>();

        if (!package_detail::is_entity_asset(relative, plan.from_root)) {
            return false;
        }

        if (std::ranges::find(plan.originals, relative) !=
            plan.originals.end()) {
            continue;
        }

        const std::string entry_name =
            std::string(package_detail::asset_prefix) + relative;

        const auto asset = std::ranges::find_if(
            entries, [&entry_name](const archive_entry &e) {
                return e.name == entry_name;
            });

        if (asset == entries.end()) {
            return false;
        }

        plan.originals.push_back(relative);

        plan.staged_paths.push_back(plan.to_root +
                                    relative.substr(plan.from_root.size()));

        plan.payloads.push_back(&*asset);
    }

    return true;
}

/// Guards against smuggled files: every archive payload but the manifest must
/// be one of the declared assets.
bool entries_in_plan(const std::vector<archive_entry> &entries,
                     const std::vector<std::string> &originals) {
    return std::ranges::all_of(
        entries, [&originals](const archive_entry &entry) {
            if (entry.name.empty() || entry.name.back() == '/' ||
                entry.name == package_detail::manifest_name) {
                return true;
            }

            if (!entry.name.starts_with(package_detail::asset_prefix)) {
                return false;
            }

            const std::string relative =
                entry.name.substr(package_detail::asset_prefix.size());

            return std::ranges::find(originals, relative) != originals.end();
        });
}

/// Turns the staged entity document into its final bytes: parse, re-point the
/// stored paths, re-dump; false on any malformed document.
bool rewrite_staged_entity(std::vector<std::uint8_t> &bytes, package_kind kind,
                           const path_prefix_pair &prefixes,
                           const std::string &destination) {
    json document;

    try {
        document = json::parse(bytes.begin(), bytes.end());
    } catch (const std::exception &) {
        return false;
    }

    if (!rewrite_entity_document(document, kind, prefixes, destination)) {
        return false;
    }

    const std::string text = document.dump(4);
    bytes.assign(text.begin(), text.end());
    return true;
}

bool write_staged(const std::string &temporary_root,
                  const std::vector<std::string> &staged_paths,
                  const std::vector<std::vector<std::uint8_t>> &written) {
    if (!engine::platform::file::make_dir(temporary_root)) {
        return false;
    }

    for (std::size_t index = 0; index < staged_paths.size(); ++index) {
        const std::string path = engine::platform::file::join(
            {.directory = temporary_root, .name = staged_paths.at(index)});

        if (!write_bytes(path, std::as_bytes(std::span{written.at(index)}))) {
            return false;
        }
    }

    return true;
}

/// The directories one swap touches, bundled because any transposition would
/// move library folders to the wrong place.
struct commit_paths {
    std::string final_dir;
    std::string backup_dir;
    std::string staged_dir;
    std::string category_dir;
};

/// Swaps the staged directory in under the library path, parking the replaced
/// original in the backup so a failed swap can restore it.
bool commit_import(const commit_paths &paths) {
    bool moved_original = false;

    if (engine::platform::file::is_directory(paths.final_dir)) {
        moved_original = engine::platform::file::rename(
            {.source = paths.final_dir, .destination = paths.backup_dir});

        if (!moved_original) {
            return false;
        }
    }

    const bool prepared =
        engine::platform::file::is_directory(paths.category_dir) ||
        engine::platform::file::make_dir(paths.category_dir);

    bool committed = true;

    if (!prepared ||
        !engine::platform::file::rename(
            {.source = paths.staged_dir, .destination = paths.final_dir})) {
        committed = false;

        if (moved_original) {
            engine::platform::file::rename(
                {.source = paths.backup_dir, .destination = paths.final_dir});
        }
    }

    if (committed && moved_original) {
        remove_silently(paths.backup_dir);
    }

    return committed;
}

/// The entity being imported: its new id and the staged document that carries
/// it. Bundled so neither string can land in the other's slot.
struct rewrite_target {
    std::string destination;
    std::string entity_file;
};

/// Builds the final bytes of every staged asset, rewriting the entity document
/// under the new id; false on any malformed document.
bool rewrite_staged_payloads(const staging_plan &plan, package_kind kind,
                             const path_prefix_pair &prefixes,
                             const rewrite_target &target,
                             std::vector<std::vector<std::uint8_t>> &written) {
    written.clear();
    written.reserve(plan.payloads.size());

    const std::string staged_entity = plan.to_root + target.entity_file;

    for (std::size_t index = 0; index < plan.payloads.size(); ++index) {
        std::vector<std::uint8_t> bytes = plan.payloads.at(index)->bytes;

        if (plan.staged_paths.at(index) == staged_entity &&
            !rewrite_staged_entity(bytes, kind, prefixes, target.destination)) {
            return false;
        }

        written.push_back(std::move(bytes));
    }

    return true;
}

/// Refuses a name another entity already carries and a same-id target that
/// was not approved for overwrite.
std::optional<package_result> validate_import_target(const store &data,
                                                     package_kind expected,
                                                     const package_info &info,
                                                     bool overwrite) {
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

    return std::nullopt;
}

/// The directories one staged import touches, resolved from the user
/// directory; bundled because any transposition would write to the wrong
/// folder.
struct entity_commit_dirs {
    std::string temporary_root;
    std::string backup_dir;
    std::string staged_dir;
    std::string final_dir;
    std::string category_dir;
};

entity_commit_dirs make_commit_dirs(const store &data, const entity_slot &slot,
                                    const std::string &id) {
    const std::string token = engine::platform::file::random_token(16);

    const std::string temporary_root = engine::platform::file::join(
        {.directory = data.user_dir(), .name = ".manoteteimport_" + token});

    const std::string backup_dir = engine::platform::file::join(
        {.directory = data.user_dir(), .name = ".manotetebackup_" + token});

    const std::string destination_root = std::string(slot.category) + "/" + id;

    return {
        .temporary_root = temporary_root,
        .backup_dir = backup_dir,
        .staged_dir = engine::platform::file::join(
            {.directory = temporary_root, .name = destination_root}),
        .final_dir = engine::platform::file::join(
            {.directory = data.user_dir(), .name = destination_root}),
        .category_dir = engine::platform::file::join(
            {.directory = data.user_dir(), .name = slot.category}),
    };
}

/// Writes the staged files and swaps the directory into the library; false
/// when either step fails.
bool commit_staged_entity(
    const entity_commit_dirs &dirs, const staging_plan &plan,
    const std::vector<std::vector<std::uint8_t>> &written) {
    if (!write_staged(dirs.temporary_root, plan.staged_paths, written)) {
        return false;
    }

    return commit_import({
        .final_dir = dirs.final_dir,
        .backup_dir = dirs.backup_dir,
        .staged_dir = dirs.staged_dir,
        .category_dir = dirs.category_dir,
    });
}

package_result import_entity(const store &data, const std::string &package_path,
                             bool overwrite, std::string &imported_id,
                             package_kind expected, const entity_slot &slot) {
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
        std::string(slot.category) + "/" + info.source_id + "/";

    const std::string to_root =
        std::string(slot.category) + "/" + info.id + "/";

    const std::string entity_relative =
        from_root + std::string{slot.entity_file};

    const json &assets_json = manifest.at("assets");

    staging_plan plan;
    plan.from_root = from_root;
    plan.to_root = to_root;

    const path_prefix_pair prefixes{.from = from_root, .to = to_root};

    if (!stage_asset_plan(entries, assets_json, plan)) {
        return package_detail::fail(engine::i18n::key::packageErrorAsset);
    }

    if (std::ranges::find(plan.originals, entity_relative) ==
        plan.originals.end()) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    if (!entries_in_plan(entries, plan.originals)) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    std::vector<std::vector<std::uint8_t>> written;

    if (!rewrite_staged_payloads(
            plan, expected, prefixes,
            {
                .destination = info.id,
                .entity_file = std::string{slot.entity_file},
            },
            written)) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    if (std::optional<package_result> refused =
            validate_import_target(data, expected, info, overwrite)) {
        return std::move(*refused);
    }

    const entity_commit_dirs dirs = make_commit_dirs(data, slot, info.id);

    const bool committed = commit_staged_entity(dirs, plan, written);

    remove_silently(dirs.temporary_root);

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
                         package_kind::Map,
                         {.category = "maps", .entity_file = "map.json"});
}

package_result import_character(const store &data,
                                const std::string &package_path, bool overwrite,
                                std::string &imported_id) {
    return import_entity(
        data, package_path, overwrite, imported_id, package_kind::Character,
        {.category = "characters", .entity_file = "character.json"});
}
} // namespace manotete::game::data
