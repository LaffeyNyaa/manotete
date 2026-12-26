#ifndef MANOTETE_GAME_DATA_MIGRATION_RENAMER_H
#define MANOTETE_GAME_DATA_MIGRATION_RENAMER_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/migration_transaction.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"

namespace manotete::game::data::detail {
/// Applies the renames one launch migration plans: it claims a collision-free
/// name per entity, queues the folder moves behind a journal, and repoints
/// every stored path, reference and snapshot a moved id touched.
class migration_renamer {
  public:
    /// A name from `base` that no folded name in `taken` occupies, recorded so
    /// a later call cannot claim it twice.
    /// @param taken Folded names this migration already claimed.
    /// @param base Name the candidate is derived from.
    /// @return The claimed name, with a numeric suffix when the base was taken.
    /// @throws std::bad_alloc when building the candidate allocates.
    static std::string unique_name(std::vector<std::string> &taken,
                                   const std::string &base);

    /// Whether the stored entity already disagrees with the name the plan
    /// wants.
    /// @param item Stored entity to inspect.
    /// @param desired Name the plan migrates it towards.
    /// @return True when the id or the display name has to change.
    template <typename entity>
    static bool name_changed(const entity &item, const std::string &desired) {
        return item.id != desired || item.name != desired;
    }

    /// Queues the folder renames the plan implies; a failing stage rolls the
    /// whole journal back so no half-renamed library survives.
    /// @param data Store holding the in-memory library and its documents.
    /// @param journal Borrowed transaction supplied by the caller.
    /// @param items Read-only entity list borrowed for the call.
    /// @param desired Names the plan migrates each entity towards.
    /// @param category Library folder the entities live under.
    /// @return True when every folder moved; false after rolling back.
    /// @throws std::bad_alloc when allocating state or buffers.
    template <typename entity>
    static bool stage_folder_moves(store &data, migration_transaction &journal,
                                   const std::vector<entity> &items,
                                   const std::vector<std::string> &desired,
                                   const std::string &category) {
        for (std::size_t index = 0; index < items.size(); ++index) {
            const entity &item = items.at(index);

            if (!name_changed(item, desired.at(index)) ||
                item.id == desired.at(index)) {
                continue;
            }

            if (!journal.stage_folder(
                    data.path(category + "/" + item.id),
                    data.path(category + "/" + desired.at(index)))) {
                journal.rollback(data);
                return false;
            }
        }

        return true;
    }

    /// Hands every dirty entity to `rename`, which rewrites it and saves it.
    /// @param items Library list the renames apply to, modified in place.
    /// @param desired Names the plan migrates each entity towards.
    /// @param rename Callable running one entity's rename.
    /// @return True when every rename saved a document.
    /// @throws std::exception when a rename or a save fails.
    template <typename entity, typename renamer>
    static bool apply_renames(std::vector<entity> &items,
                              const std::vector<std::string> &desired,
                              renamer rename) {
        bool saved = true;

        for (std::size_t index = 0; index < items.size(); ++index) {
            if (!name_changed(items.at(index), desired.at(index))) {
                continue;
            }

            saved = rename(items.at(index), desired.at(index)) && saved;
        }

        return saved;
    }

    /// Repoints one character's paths and saves it under the desired name.
    /// @param data Store holding the in-memory library and its documents.
    /// @param item Character to rename, modified in place.
    /// @param desired Name the character migrates to.
    /// @return True when its document was written.
    /// @throws std::bad_alloc when rewriting a stored path allocates.
    static bool rename_character(store &data, character &item,
                                 const std::string &desired);

    /// Repoints one map's paths and saves it under the desired name.
    /// @param data Store holding the in-memory library and its documents.
    /// @param item Map to rename, modified in place.
    /// @param desired Name the map migrates to.
    /// @return True when its document was written.
    /// @throws std::bad_alloc when rewriting a stored path allocates.
    static bool rename_map(store &data, map &item, const std::string &desired);

    /// A script persists when either its own name moved or a character or map
    /// it references did. The snapshot follows the same renames, moving its
    /// captured character folders before their documents, so a failed move
    /// keeps the entry and its files together under the old id.
    /// @param data Store holding the in-memory library and its documents.
    /// @param item Script to rename, modified in place.
    /// @param desired Name the script migrates to.
    /// @param characters Character id renames to follow.
    /// @param maps Map id renames to follow.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool rename_script(store &data, script_document &item,
                              const std::string &desired,
                              const std::vector<id_pair> &characters,
                              const std::vector<id_pair> &maps);
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_MIGRATION_RENAMER_H
