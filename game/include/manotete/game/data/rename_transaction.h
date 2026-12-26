#ifndef MANOTETE_GAME_DATA_RENAME_TRANSACTION_H
#define MANOTETE_GAME_DATA_RENAME_TRANSACTION_H

#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data::detail {
/// The transaction every entity rename shares: it re-points and saves the
/// target, cascades into the scripts when the folder moved, and on any failed
/// save puts the folder, the entity and every script back where they were.
class rename_transaction {
  public:
    /// The identity an entity rename moves between; `cascades` marks a rename
    /// whose id change must follow through to the scripts referring to it.
    struct ids {
        std::string_view old_id;
        std::string_view new_id;
        bool moved = false;
        bool cascades = false;
    };

    /// Rewrites and saves every script that refers to a renamed character or
    /// map; false when any script save failed.
    /// @param data Store holding the in-memory library and its documents.
    /// @param rename Read-only id_pair borrowed for the call.
    /// @param characters True when the rename cascades to character references.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool save_script_renames(store &data, const id_pair &rename,
                                    bool characters);

    /// Puts every script back to its pre-edit snapshot and saves it again, so a
    /// failed rename leaves no half-applied script state.
    /// @param data Store holding the in-memory library and its documents.
    /// @param scripts Pre-edit script snapshots used to restore state.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void restore_scripts(store &data,
                                const std::vector<script_document> &scripts);

    /// @param data Store holding the in-memory library and its documents.
    /// @param target Destination selected by the current layout or request.
    /// @param original State before the operation, kept for rollback.
    /// @param scripts Pre-edit script snapshots used to restore state.
    /// @param moved_ids Read-only ids borrowed for the call.
    /// @param rewrite_paths Borrowed rewrite_paths_fn supplied by the caller.
    /// @param save_entity Borrowed save_entity_fn supplied by the caller.
    /// @param cascade_scripts Borrowed cascade_scripts_fn supplied by the
    /// caller.
    /// @param move_back Borrowed move_directory_back_fn supplied by the caller.
    /// @return Borrowed UTF-8 text valid while the underlying state lives.
    /// @throws std::bad_alloc when allocating state or buffers.
    template <typename entity, typename rewrite_paths_fn,
              typename save_entity_fn, typename cascade_scripts_fn,
              typename move_directory_back_fn>
    static std::string_view commit_rename(
        store &data, entity &target, const entity &original,
        const std::vector<script_document> &scripts, const ids &moved_ids,
        rewrite_paths_fn rewrite_paths, save_entity_fn save_entity,
        cascade_scripts_fn cascade_scripts, move_directory_back_fn move_back) {
        const id_pair rename{std::string(moved_ids.old_id),
                             std::string(moved_ids.new_id)};

        if (moved_ids.moved) {
            rewrite_paths(target, rename);
            target.id = rename.second;
        }

        target.name = rename.second;

        bool saved = save_entity(target);

        if (moved_ids.moved && moved_ids.cascades) {
            saved = cascade_scripts(rename) && saved;
        }

        if (saved) {
            return {};
        }

        if (moved_ids.moved) {
            move_back();
        }

        target = original;
        std::ignore = save_entity(original);

        if (moved_ids.moved && moved_ids.cascades) {
            rename_transaction::restore_scripts(data, scripts);
        }

        return engine::i18n::key::errRenameFailed;
    }
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_RENAME_TRANSACTION_H
