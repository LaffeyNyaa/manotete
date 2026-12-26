#include "manotete/game/data/rename_transaction.h"

#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data::detail {
bool rename_transaction::save_script_renames(store &data, const id_pair &rename,
                                             bool characters) {
    const std::vector<id_pair> renames{rename};
    bool saved = true;

    for (script_document &script : data.scripts()) {
        bool changed = false;

        if (characters) {
            if (script_snapshot_io::script_snapshot_has_character(
                    script, rename.first)) {
                // The folder moves first: a failed move leaves the entry and
                // its files under the old id instead of a half-moved pair.
                if (!script_snapshot_io::
                        script_snapshot_rename_character_folder(data, script.id,
                                                                rename)) {
                    saved = false;
                    continue;
                }

                script_snapshot_io::script_snapshot_rename_character(script,
                                                                     rename);

                changed = true;
            }

            changed =
                entity_paths::rewrite_script_references(script, renames, {}) ||
                changed;
        } else {
            script_snapshot_io::script_snapshot_rename_map(script, rename);

            changed =
                entity_paths::rewrite_script_references(script, {}, renames) ||
                changed;
        }

        if (!changed) {
            continue;
        }

        // The sidecar documents follow the rewritten entries; the const save
        // below covers only script.json, so a rename never re-merges the
        // library into the snapshot.
        std::ignore = script_snapshot_io::script_snapshot_write(data, script);

        const script_document &stored = script;
        saved = data.script_save(stored) && saved;
    }

    return saved;
}

void rename_transaction::restore_scripts(
    store &data, const std::vector<script_document> &scripts) {
    data.scripts() = scripts;

    for (const script_document &script : data.scripts()) {
        std::ignore = data.script_save(script);
    }
}
} // namespace manotete::game::data::detail
