#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_import_io.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {} // namespace

package_result script_package_io::stage_script_import(
    const data::store &data, const std::string &package_path,
    data::script_document &document, std::string &imported_id) {
    std::vector<engine::platform::archive::entry> entries;
    package_import_io::manifest_parts manifest;

    if (!package_import_io::read_package_manifest(data, package_path, entries,
                                                  manifest)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    data::script_document imported;

    if (!package_json_codec::script_from_json(manifest.script, imported)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string destination = data::name_trim(imported.name);

    if (std::optional<package_result> invalid =
            package_import_io::validate_import_name(data, destination)) {
        return std::move(*invalid);
    }

    const package_import_io::imported_map_ids map_ids =
        package_import_io::read_map_ids(manifest.map);

    if (manifest.version == package_version_v1 && !map_ids.new_id.empty() &&
        !data::name_usable(map_ids.new_id)) {
        return fail_named(engine::i18n::key::packageErrorName, map_ids.new_id);
    }

    std::vector<package_import_io::package_payload> payloads;

    if (manifest.version == package_version) {
        if (!package_import_io::collect_tree_payloads(entries, payloads)) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }
    } else if (!package_import_io::collect_import_assets(manifest.assets,
                                                         entries, payloads)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string old_id = imported.id;

    if (manifest.version == package_version_v1) {
        if (!package_import_io::adopt_import_names(imported, payloads,
                                                   destination, map_ids.old_id,
                                                   map_ids.new_id)) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }

        // A v1 package named library assets it no longer writes: they were
        // either dead weight or a silent overwrite of this machine's own
        // files, so everything outside the script folder is dropped.
        const std::string keep = "scripts/" + destination + "/";

        std::erase_if(
            payloads,
            [&keep](const package_import_io::package_payload &payload) {
                return !payload.first.starts_with(keep);
            });
    } else {
        if (!package_import_io::adopt_import_names(imported, payloads,
                                                   destination, {}, {})) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }

        package_import_io::rewrite_snapshot_payloads(payloads, destination,
                                                     old_id);
    }

    const std::string temporary_dir = engine::platform::file::join({
        .directory = data.user_dir(),
        .name = ".manotetescript_import_" +
                engine::platform::file::file_io::random_token(16),
    });

    if (!engine::platform::file::file_io::make_dir(temporary_dir)) {
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!package_import_io::assemble_import(temporary_dir, payloads, imported,
                                            destination)) {
        engine::platform::file::file_io::remove_tree_quiet(temporary_dir);
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!package_import_io::commit_import(data, temporary_dir, payloads,
                                          destination)) {
        engine::platform::file::file_io::remove_tree_quiet(temporary_dir);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    engine::platform::file::file_io::remove_tree_quiet(temporary_dir);

    // The imported snapshot sidecars are already on disk at their rewritten
    // paths, so the document leaves the import with its own cast and map.
    data::script_snapshot_io::script_snapshot_load(data, imported);

    document = std::move(imported);
    imported_id = destination;

    package_result result;
    result.ok = true;
    return result;
}

package_result script_package_io::import_script(data::store &data,
                                                const std::string &package_path,
                                                std::string &imported_id) {
    data::script_document imported;

    const package_result result = script_package_io::stage_script_import(
        data, package_path, imported, imported_id);

    if (result.ok) {
        data.scripts().push_back(std::move(imported));
    }

    return result;
}
} // namespace manotete::game::script
