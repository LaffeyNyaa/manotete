#ifndef MANOTETE_GAME_DATA_MIGRATION_H
#define MANOTETE_GAME_DATA_MIGRATION_H

#include "manotete/game/data/model.h"

namespace manotete::game::data {
/** Brings a just-loaded library onto the id-is-display-name layout: repairs
    unusable names, renames folders, repoints entity and script paths, and
    rewrites script references. A failure restores every original folder and
    document, so the next launch retries from the same state. */
startup_renames migrate_store(store &data);
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MIGRATION_H
