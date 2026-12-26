#include "manotete/game/data/migration_transaction.h"

#include <ranges>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"

namespace manotete::game::data::detail {
migration_transaction::migration_transaction(store &data)
    : characters_(data.characters()), maps_(data.maps()),
      scripts_(data.scripts()) {}

bool migration_transaction::stage_folder(const std::string &from,
                                         const std::string &to) {
    entry item;
    item.from = from;
    item.to = to;
    item.temporary = engine::platform::file::file_io::temp_path(from);

    if (!engine::platform::file::file_io::rename(
            {.source = from, .destination = item.temporary})) {
        return false;
    }

    items_.push_back(std::move(item));
    return true;
}

bool migration_transaction::commit() {
    for (entry &item : items_) {
        if (!engine::platform::file::file_io::rename(
                {.source = item.temporary, .destination = item.to})) {
            return false;
        }

        item.committed = true;
    }

    return true;
}

void migration_transaction::rollback(store &data) {
    rollback_folders();

    data.characters() = std::move(characters_);
    data.maps() = std::move(maps_);
    data.scripts() = std::move(scripts_);

    for (const character &item : data.characters()) {
        std::ignore = data.character_save(item);
    }

    for (const map &item : data.maps()) {
        std::ignore = data.map_save(item);
    }

    for (const script_document &item : data.scripts()) {
        std::ignore = data.script_save(item);
    }
}

void migration_transaction::rollback_folders() {
    for (const entry &item : items_ | std::views::reverse) {
        if (item.committed) {
            engine::platform::file::file_io::rename(
                {.source = item.to, .destination = item.temporary});
        }

        engine::platform::file::file_io::rename(
            {.source = item.temporary, .destination = item.from});
    }

    items_.clear();
}
} // namespace manotete::game::data::detail
