#include "manotete/game/data/rename_transaction.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"

bool mano_rename_transaction_save_script_renames(const mano_store_t *data,
                                                 const mano_id_pair_t *rename,
                                                 bool characters) {
    if (data == NULL || rename == NULL) {
        return false;
    }

    const mano_id_pair_list_t renames = {(mano_id_pair_t *)rename, 1U, 1U};
    const mano_id_pair_list_t empty = {NULL, 0U, 0U};
    bool saved = true;
    mano_script_list_t *scripts = mano_store_scripts_mut(data);

    if (scripts == NULL) {
        return false;
    }

    for (size_t index = 0U; index < scripts->count; ++index) {
        mano_script_document_t *script = &scripts->items[index];
        bool changed = false;

        if (characters) {
            const char *old_id = rename->from;

            if (mano_script_snapshot_has_character(
                    script, old_id, old_id != NULL ? strlen(old_id) : 0U)) {
                // The folder moves first: a failed move leaves the entry and
                // its files under the old id instead of a half-moved pair.
                const char *script_id = script->id;

                if (!mano_script_snapshot_rename_character_folder(
                        data, script_id,
                        script_id != NULL ? strlen(script_id) : 0U, rename)) {
                    saved = false;
                    continue;
                }

                mano_script_snapshot_rename_character(script, rename);
                changed = true;
            }

            changed = mano_entity_paths_rewrite_script_references(
                          script, &renames, &empty) ||
                      changed;
        } else {
            mano_script_snapshot_rename_map(script, rename);

            changed = mano_entity_paths_rewrite_script_references(
                          script, &empty, &renames) ||
                      changed;
        }

        if (!changed) {
            continue;
        }

        // The sidecar documents follow the rewritten entries; the document
        // save below covers only script.json, so a rename never re-merges the
        // library into the snapshot.
        (void)mano_script_snapshot_write(data, script);
        saved = mano_store_script_save_document(data, script) && saved;
    }

    return saved;
}

void mano_rename_transaction_restore_scripts(
    const mano_store_t *data, const mano_script_list_t *scripts) {
    if (data == NULL || scripts == NULL) {
        return;
    }

    (void)mano_store_scripts_replace(data, scripts);
    mano_script_list_t *mutable = mano_store_scripts_mut(data);

    if (mutable == NULL) {
        return;
    }

    for (size_t index = 0U; index < mutable->count; ++index) {
        (void)mano_store_script_save_document(data, &mutable->items[index]);
    }
}
