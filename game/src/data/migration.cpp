#include "mano/game/data/migration.h"

#include <random>
#include <string>
#include <utility>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/entity_paths.h"
#include "mano/game/data/naming.h"

namespace mano::game::data {

namespace {

bool folded_taken(const std::vector<std::string> &taken,
                  const std::string &folded) {
    for (const std::string &value : taken) {
        if (value == folded) {
            return true;
        }
    }

    return false;
}

std::string suffixed(const std::string &base, const std::string &tail) {
    std::string candidate = name_fit(base, tail.size());

    while (!candidate.empty() &&
           (candidate.back() == '.' || candidate.back() == ' ')) {
        candidate.pop_back();
    }

    candidate += tail;
    return candidate;
}

std::string unique_name(std::vector<std::string> &taken,
                        const std::string &desired) {
    std::string candidate = desired;

    for (std::size_t suffix = 2; folded_taken(taken, name_folded(candidate));
         ++suffix) {
        candidate = suffixed(desired, " " + std::to_string(suffix));
    }

    taken.push_back(name_folded(candidate));
    return candidate;
}

std::string random_token() {
    static std::random_device device;
    return std::to_string(device());
}

/** Moves every changed folder through a temporary name, so two entities that
    swap names, or change only case, never collide on an existing folder. */
class folder_moves {
  public:
    bool stage(const std::string &from, const std::string &to) {
        entry item;
        item.from = from;
        item.to = to;
        item.temporary = from + ".manomove_" + random_token();

        if (!engine::platform::file::rename(from, item.temporary)) {
            return false;
        }

        items_.push_back(std::move(item));
        return true;
    }

    bool commit() {
        for (std::size_t index = 0; index < items_.size(); ++index) {
            if (!engine::platform::file::rename(items_[index].temporary,
                                                items_[index].to)) {
                return false;
            }

            items_[index].committed = true;
        }

        return true;
    }

    /** Returns every committed folder to its original place. */
    void rollback() {
        for (auto it = items_.rbegin(); it != items_.rend(); ++it) {
            if (it->committed) {
                engine::platform::file::rename(it->to, it->temporary);
            }

            engine::platform::file::rename(it->temporary, it->from);
        }

        items_.clear();
    }

  private:
    struct entry {
        std::string from;
        std::string temporary;
        std::string to;
        bool committed = false;
    };

    std::vector<entry> items_;
};

class transaction {
  public:
    transaction(store &data)
        : data_(data), characters_(data.characters()), maps_(data.maps()),
          scripts_(data.scripts()) {}

    folder_moves &folders() { return folders_; }

    /** Restores the pre-migration memory, folders and documents. */
    void rollback() {
        folders_.rollback();

        data_.characters() = std::move(characters_);
        data_.maps() = std::move(maps_);
        data_.scripts() = std::move(scripts_);

        for (const character &item : data_.characters()) {
            data_.character_save(item);
        }

        for (const map &item : data_.maps()) {
            data_.map_save(item);
        }

        for (const script_document &item : data_.scripts()) {
            data_.script_save(item);
        }
    }

  private:
    store &data_;
    std::vector<character> characters_;
    std::vector<map> maps_;
    std::vector<script_document> scripts_;
    folder_moves folders_;
};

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
        plan.desired.push_back(unique_name(
            taken,
            name_repair(item.name.empty() ? item.id : item.name, fallback)));
    }

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (plan.desired[index] != items[index].id) {
            plan.changed.emplace_back(items[index].id, plan.desired[index]);
        }
    }

    return plan;
}

template <typename entity>
bool name_dirty(const entity &item, const std::string &desired) {
    return item.id != desired || item.name != desired;
}

template <typename entity>
bool any_dirty(const std::vector<entity> &items,
               const std::vector<std::string> &desired) {
    for (std::size_t index = 0; index < items.size(); ++index) {
        if (name_dirty(items[index], desired[index])) {
            return true;
        }
    }

    return false;
}

} // namespace

startup_renames migrate_store(store &data) {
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

    transaction journal(data);
    folder_moves &folders = journal.folders();

    for (std::size_t index = 0; index < data.characters().size(); ++index) {
        character &item = data.characters()[index];

        if (!name_dirty(item, character_plan.desired[index])) {
            continue;
        }

        if (item.id != character_plan.desired[index] &&
            !folders.stage(
                data.path("characters/" + item.id),
                data.path("characters/" + character_plan.desired[index]))) {
            journal.rollback();
            return {};
        }
    }

    for (std::size_t index = 0; index < data.maps().size(); ++index) {
        map &item = data.maps()[index];

        if (!name_dirty(item, map_plan.desired[index])) {
            continue;
        }

        if (item.id != map_plan.desired[index] &&
            !folders.stage(data.path("maps/" + item.id),
                           data.path("maps/" + map_plan.desired[index]))) {
            journal.rollback();
            return {};
        }
    }

    for (std::size_t index = 0; index < data.scripts().size(); ++index) {
        script_document &item = data.scripts()[index];

        if (!name_dirty(item, script_plan.desired[index])) {
            continue;
        }

        if (item.id != script_plan.desired[index] &&
            !folders.stage(
                data.path("scripts/" + item.id),
                data.path("scripts/" + script_plan.desired[index]))) {
            journal.rollback();
            return {};
        }
    }

    if (!folders.commit()) {
        journal.rollback();
        return {};
    }

    bool saved = true;

    for (std::size_t index = 0; index < data.characters().size(); ++index) {
        character &item = data.characters()[index];

        if (!name_dirty(item, character_plan.desired[index])) {
            continue;
        }

        if (item.id != character_plan.desired[index]) {
            rewrite_character_paths(item, item.id,
                                    character_plan.desired[index]);

            item.id = character_plan.desired[index];
        }

        item.name = character_plan.desired[index];
        saved = data.character_save(item) && saved;
    }

    for (std::size_t index = 0; index < data.maps().size(); ++index) {
        map &item = data.maps()[index];

        if (!name_dirty(item, map_plan.desired[index])) {
            continue;
        }

        if (item.id != map_plan.desired[index]) {
            rewrite_map_paths(item, item.id, map_plan.desired[index]);
            item.id = map_plan.desired[index];
        }

        item.name = map_plan.desired[index];
        saved = data.map_save(item) && saved;
    }

    for (std::size_t index = 0; index < data.scripts().size(); ++index) {
        script_document &item = data.scripts()[index];

        const bool references = rewrite_script_references(
            item, character_plan.changed, map_plan.changed);

        const bool name_changed = name_dirty(item, script_plan.desired[index]);

        if (!references && !name_changed) {
            continue;
        }

        if (item.id != script_plan.desired[index]) {
            rewrite_script_voice_paths(item, item.id,
                                       script_plan.desired[index]);

            item.id = script_plan.desired[index];
        }

        item.name = script_plan.desired[index];
        saved = data.script_save(item) && saved;
    }

    if (!saved) {
        journal.rollback();
        return {};
    }

    startup_renames renames;
    renames.characters = character_plan.changed;
    return renames;
}

} // namespace mano::game::data
