#include "manotete/game/data/migration.h"

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/migration_renamer.h"
#include "manotete/game/data/migration_transaction.h"
#include "manotete/game/data/naming.h"

namespace manotete::game::data {
namespace {
/// The names one entity kind migrates to, together with the pairs whose id
/// actually moves, so a later document only follows the references it must.
struct rename_plan {
    std::vector<std::string> desired;
    std::vector<id_pair> changed;
};

template <typename entity>
rename_plan plan_names(const std::vector<entity> &items,
                       const std::string &fallback) {
    std::vector<std::string> taken;
    rename_plan plan;
    plan.desired.reserve(items.size());

    for (const entity &item : items) {
        plan.desired.push_back(migration_renamer::unique_name(
            taken,
            name_repair(item.name.empty() ? item.id : item.name, fallback)));
    }

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (plan.desired.at(index) != items.at(index).id) {
            plan.changed.emplace_back(items.at(index).id,
                                      plan.desired.at(index));
        }
    }

    return plan;
}

template <typename entity>
bool any_dirty(const std::vector<entity> &items,
               const std::vector<std::string> &desired) {
    for (std::size_t index = 0; index < items.size(); ++index) {
        if (migration_renamer::name_changed(items.at(index),
                                            desired.at(index))) {
            return true;
        }
    }

    return false;
}
} // namespace

startup_renames store::migrate_store(store &data) {
    const rename_plan character_plan = plan_names(
        data.characters(),
        std::string(engine::i18n::tr(engine::i18n::key::characterNew)));

    const rename_plan map_plan = plan_names(
        data.maps(), std::string(engine::i18n::tr(engine::i18n::key::mapNew)));

    const rename_plan script_plan =
        plan_names(data.scripts(),
                   std::string(engine::i18n::tr(engine::i18n::key::scriptNew)));

    const bool dirty = any_dirty(data.characters(), character_plan.desired) ||
                       any_dirty(data.maps(), map_plan.desired) ||
                       any_dirty(data.scripts(), script_plan.desired);

    if (!dirty) {
        return {};
    }

    migration_transaction journal(data);

    if (!migration_renamer::stage_folder_moves(data, journal, data.characters(),
                                               character_plan.desired,
                                               "characters") ||
        !migration_renamer::stage_folder_moves(data, journal, data.maps(),
                                               map_plan.desired, "maps") ||
        !migration_renamer::stage_folder_moves(
            data, journal, data.scripts(), script_plan.desired, "scripts")) {
        return {};
    }

    if (!journal.commit()) {
        journal.rollback(data);
        return {};
    }

    bool saved = migration_renamer::apply_renames(
        data.characters(), character_plan.desired,
        [&](character &item, const std::string &name) {
            return migration_renamer::rename_character(data, item, name);
        });

    saved = migration_renamer::apply_renames(
                data.maps(), map_plan.desired,
                [&](map &item, const std::string &name) {
                    return migration_renamer::rename_map(data, item, name);
                }) &&
            saved;

    // Reference rewrites run over every script, not only the renamed ones.
    for (std::size_t index = 0; index < data.scripts().size(); ++index) {
        script_document &item = data.scripts().at(index);

        saved = migration_renamer::rename_script(
                    data, item, script_plan.desired.at(index),
                    character_plan.changed, map_plan.changed) &&
                saved;
    }

    if (!saved) {
        journal.rollback(data);
        return {};
    }

    startup_renames renames;
    renames.characters = character_plan.changed;
    return renames;
}
} // namespace manotete::game::data
