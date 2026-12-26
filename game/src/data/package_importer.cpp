#include "manotete/game/data/package_importer.h"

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

namespace manotete::game::data::detail {
struct package_importer::impl {
    using json = nlohmann::ordered_json;

    /// One list of the entity document whose items carry a file field, bundled
    /// so the two keys can never trade places.
    struct list_retarget {
        std::string_view list_key;
        std::string_view field_key;
    };

    /// The staged payloads of one import: where every file comes from, where it
    /// lands and the archive entries carrying it.
    struct staging_plan {
        std::string from_root;
        std::string to_root;
        std::vector<std::string> originals;
        std::vector<std::string> staged_paths;
        std::vector<const engine::platform::archive::entry *> payloads;
    };

    /// The directories one commit swaps between; bundled so a staged copy can
    /// never trade places with the final one.
    struct commit_paths {
        std::string final_dir;
        std::string backup_dir;
        std::string staged_dir;
        std::string category_dir;
    };

    /// How the staged entity document is repointed before it lands; bundled so
    /// the identity and the file name can never trade places.
    struct rewrite_target {
        std::string destination;
        std::string entity_file;
    };

    /// Every directory one staged entity commit touches, resolved once so the
    /// commit never recomputes a path while it moves folders.
    struct commit_dirs {
        std::string temporary_root;
        std::string backup_dir;
        std::string staged_dir;
        std::string final_dir;
        std::string category_dir;
    };

    static void remove_silently(const std::string &path);

    static bool write_bytes(const std::string &path,
                            engine::core::const_byte_span bytes);

    static bool entity_present(const store &data, package_kind kind,
                               const std::string &id);

    static bool entries_in_plan(
        const std::vector<engine::platform::archive::entry> &entries,
        const std::vector<std::string> &originals);

    static bool
    write_staged(const std::string &temporary_root,
                 const std::vector<std::string> &staged_paths,
                 const std::vector<std::vector<std::uint8_t>> &written);

    static bool commit_import(const commit_paths &paths);

    static std::optional<package_result>
    validate_import_target(const store &data, package_kind expected,
                           const package_info &info, bool overwrite);

    static commit_dirs make_commit_dirs(const store &data, const slot &target,
                                        const std::string &id);

    static bool
    commit_staged_entity(const commit_dirs &dirs, const staging_plan &plan,
                         const std::vector<std::vector<std::uint8_t>> &written);

    static bool rewrite_field(json &container, std::string_view key,
                              const path_prefix_pair &prefixes);

    static bool rewrite_list_field(json &document, const list_retarget &target,
                                   const path_prefix_pair &prefixes);

    static bool rewrite_entity_document(json &document, package_kind kind,
                                        const path_prefix_pair &prefixes,
                                        const std::string &destination);

    static bool stage_asset_plan(
        const std::vector<engine::platform::archive::entry> &entries,
        const json &assets_json, staging_plan &plan);

    static bool rewrite_staged_entity(std::vector<std::uint8_t> &bytes,
                                      package_kind kind,
                                      const path_prefix_pair &prefixes,
                                      const std::string &destination);

    static bool
    rewrite_staged_payloads(const staging_plan &plan, package_kind kind,
                            const path_prefix_pair &prefixes,
                            const rewrite_target &target,
                            std::vector<std::vector<std::uint8_t>> &written);
};

void package_importer::impl::remove_silently(const std::string &path) {
    std::error_code error;

    std::filesystem::remove_all(
        engine::platform::file::file_io::native_path(path), error);
}

bool package_importer::impl::write_bytes(const std::string &path,
                                         engine::core::const_byte_span bytes) {
    if (!package_detail::ensure_parent(path)) {
        return false;
    }

    return engine::platform::file::file_io::write(path, bytes.data(),
                                                  bytes.size());
}

bool package_importer::impl::entity_present(const store &data,
                                            package_kind kind,
                                            const std::string &id) {
    const std::string_view category =
        kind == package_kind::Map ? "maps" : "characters";

    const std::string directory = engine::platform::file::join({
        .directory = data.user_dir(),
        .name = std::string(category) + "/" + id,
    });

    if (engine::platform::file::file_io::exists(directory) ||
        engine::platform::file::file_io::is_directory(directory)) {
        return true;
    }

    if (kind == package_kind::Map) {
        return std::ranges::find(data.maps(), id, &map::id) !=
               data.maps().end();
    }

    return std::ranges::find(data.characters(), id, &character::id) !=
           data.characters().end();
}

bool package_importer::impl::entries_in_plan(
    const std::vector<engine::platform::archive::entry> &entries,
    const std::vector<std::string> &originals) {
    return std::ranges::all_of(
        entries, [&originals](const engine::platform::archive::entry &entry) {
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

bool package_importer::impl::write_staged(
    const std::string &temporary_root,
    const std::vector<std::string> &staged_paths,
    const std::vector<std::vector<std::uint8_t>> &written) {
    if (!engine::platform::file::file_io::make_dir(temporary_root)) {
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

bool package_importer::impl::commit_import(const commit_paths &paths) {
    bool moved_original = false;

    if (engine::platform::file::file_io::is_directory(paths.final_dir)) {
        moved_original = engine::platform::file::file_io::rename(
            {.source = paths.final_dir, .destination = paths.backup_dir});

        if (!moved_original) {
            return false;
        }
    }

    const bool prepared =
        engine::platform::file::file_io::is_directory(paths.category_dir) ||
        engine::platform::file::file_io::make_dir(paths.category_dir);

    bool committed = true;

    if (!prepared ||
        !engine::platform::file::file_io::rename(
            {.source = paths.staged_dir, .destination = paths.final_dir})) {
        committed = false;

        if (moved_original) {
            engine::platform::file::file_io::rename(
                {.source = paths.backup_dir, .destination = paths.final_dir});
        }
    }

    if (committed && moved_original) {
        remove_silently(paths.backup_dir);
    }

    return committed;
}

std::optional<package_result> package_importer::impl::validate_import_target(
    const store &data, package_kind expected, const package_info &info,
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

package_importer::impl::commit_dirs
package_importer::impl::make_commit_dirs(const store &data, const slot &target,
                                         const std::string &id) {
    const std::string token = engine::platform::file::file_io::random_token(16);

    const std::string temporary_root = engine::platform::file::join(
        {.directory = data.user_dir(), .name = ".manoteteimport_" + token});

    const std::string backup_dir = engine::platform::file::join(
        {.directory = data.user_dir(), .name = ".manotetebackup_" + token});

    const std::string destination_root =
        std::string(target.category) + "/" + id;

    return {
        .temporary_root = temporary_root,
        .backup_dir = backup_dir,
        .staged_dir = engine::platform::file::join(
            {.directory = temporary_root, .name = destination_root}),
        .final_dir = engine::platform::file::join(
            {.directory = data.user_dir(), .name = destination_root}),
        .category_dir = engine::platform::file::join(
            {.directory = data.user_dir(), .name = target.category}),
    };
}

bool package_importer::impl::commit_staged_entity(
    const commit_dirs &dirs, const staging_plan &plan,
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

bool package_importer::impl::rewrite_field(json &container,
                                           std::string_view key,
                                           const path_prefix_pair &prefixes) {
    const auto found = container.find(key);

    if (found == container.end() || !found->is_string()) {
        return true;
    }

    const std::string rewritten =
        rewrite_path_prefix(found->get<std::string>(), prefixes);

    // A field the package never staged under its own root either points
    // outside the library or names a file the package does not carry; letting
    // it through would publish whatever the path resolves to on this machine.
    if (!rewritten.empty() &&
        !package_detail::is_entity_asset(rewritten, std::string(prefixes.to))) {
        return false;
    }

    *found = rewritten;
    return true;
}

bool package_importer::impl::rewrite_list_field(
    json &document, const list_retarget &target,
    const path_prefix_pair &prefixes) {
    const auto list = document.find(target.list_key);

    if (list == document.end() || !list->is_array()) {
        return true;
    }

    for (json &item : *list) {
        if (item.is_object() &&
            !rewrite_field(item, target.field_key, prefixes)) {
            return false;
        }
    }

    return true;
}

bool package_importer::impl::rewrite_entity_document(
    json &document, package_kind kind, const path_prefix_pair &prefixes,
    const std::string &destination) {
    if (!document.is_object()) {
        return false;
    }

    document.update({{"id", destination}});
    document.update({{"name", destination}});

    if (kind == package_kind::Character) {
        if (!rewrite_field(document, "voice", prefixes)) {
            return false;
        }

        if (!rewrite_list_field(
                document, {.list_key = "expressions", .field_key = "sprite"},
                prefixes)) {
            return false;
        }

        return rewrite_list_field(
            document, {.list_key = "presets", .field_key = "voice"}, prefixes);
    }

    if (!rewrite_field(document, "thumbnail", prefixes)) {
        return false;
    }

    if (!rewrite_list_field(
            document, {.list_key = "scenes", .field_key = "image"}, prefixes)) {
        return false;
    }

    return rewrite_list_field(
        document, {.list_key = "musics", .field_key = "rel"}, prefixes);
}

bool package_importer::impl::stage_asset_plan(
    const std::vector<engine::platform::archive::entry> &entries,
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
            entries, [&entry_name](const engine::platform::archive::entry &e) {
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

bool package_importer::impl::rewrite_staged_entity(
    std::vector<std::uint8_t> &bytes, package_kind kind,
    const path_prefix_pair &prefixes, const std::string &destination) {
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

bool package_importer::impl::rewrite_staged_payloads(
    const staging_plan &plan, package_kind kind,
    const path_prefix_pair &prefixes, const rewrite_target &target,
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

package_result package_importer::import_entity(
    const store &data, const std::string &package_path, bool overwrite,
    std::string &imported_id, package_kind expected, const slot &target) {
    std::vector<engine::platform::archive::entry> entries;
    impl::json manifest;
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
        std::string(target.category) + "/" + info.source_id + "/";

    const std::string to_root =
        std::string(target.category) + "/" + info.id + "/";

    const std::string entity_relative =
        from_root + std::string{target.entity_file};

    const impl::json &assets_json = manifest.at("assets");

    impl::staging_plan plan;
    plan.from_root = from_root;
    plan.to_root = to_root;

    const path_prefix_pair prefixes{.from = from_root, .to = to_root};

    if (!impl::stage_asset_plan(entries, assets_json, plan)) {
        return package_detail::fail(engine::i18n::key::packageErrorAsset);
    }

    if (std::ranges::find(plan.originals, entity_relative) ==
        plan.originals.end()) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    if (!impl::entries_in_plan(entries, plan.originals)) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    std::vector<std::vector<std::uint8_t>> written;

    if (!impl::rewrite_staged_payloads(
            plan, expected, prefixes,
            {
                .destination = info.id,
                .entity_file = std::string{target.entity_file},
            },
            written)) {
        return package_detail::fail(engine::i18n::key::packageErrorFormat);
    }

    if (std::optional<package_result> refused =
            impl::validate_import_target(data, expected, info, overwrite)) {
        return std::move(*refused);
    }

    const impl::commit_dirs dirs =
        impl::make_commit_dirs(data, target, info.id);

    const bool committed = impl::commit_staged_entity(dirs, plan, written);

    impl::remove_silently(dirs.temporary_root);

    if (!committed) {
        return package_detail::fail(engine::i18n::key::packageErrorImport);
    }

    imported_id = info.id;

    package_result result;
    result.ok = true;
    return result;
}
} // namespace manotete::game::data::detail
