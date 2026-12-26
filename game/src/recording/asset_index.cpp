#include "manotete/game/recording/asset_index.h"

#include <string>
#include <utility>

#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"

namespace manotete::game::recording::recorder_detail {
asset_index::asset_index(const net::session &session) {
    if (session.context().resources == nullptr) {
        return;
    }

    rel_by_path_.reserve(session.context().resources->entries().size() +
                         session.context().owned.size());

    for (const net::resource_entry &entry :
         session.context().resources->entries()) {
        if (entry.available && !entry.rel.empty()) {
            rel_by_path_.emplace(entry.path, entry.rel);
        }
    }

    for (const net::owned_resource &owned : session.context().owned) {
        if (!owned.rel.empty()) {
            rel_by_path_.emplace(owned.path, owned.rel);
        }
    }
}

const std::string *asset_index::find(const std::string &path) const {
    const auto found = rel_by_path_.find(path);
    return found == rel_by_path_.end() ? nullptr : &found->second;
}
} // namespace manotete::game::recording::recorder_detail
