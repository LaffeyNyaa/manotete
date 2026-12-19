#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
bool session::script_available() const {
    return host && server_state != nullptr;
}

std::vector<std::string> session::script_library() const {
    std::vector<std::string> names;

    if (!script_available() || !admin_logged || game == nullptr ||
        game->data == nullptr) {
        return names;
    }

    const auto &documents = game->data->scripts();

    names.reserve(documents.size());

    std::ranges::transform(
        documents, std::back_inserter(names),
        [](const data::script_document &document) { return document.name; });

    return names;
}

std::vector<play::script_entry> session::script_added() const {
    std::vector<play::script_entry> entries;

    if (!script_available() || !admin_logged) {
        return entries;
    }

    const bool synced = server_detail::scripts_ready(*server_state);

    entries.reserve(server_state->scripts.size());

    std::ranges::transform(server_state->scripts, std::back_inserter(entries),
                           [synced](const server_script &published) {
                               play::script_entry entry;

                               entry.name = published.name;
                               entry.scenes = published.scenes;
                               entry.lines = published.lines;
                               entry.added = true;

                               entry.published = published.published &&
                                                 published.pending == 0;

                               entry.synced = entry.published && synced;

                               return entry;
                           });

    return entries;
}

std::vector<std::string> session::script_teleport_scenes() const {
    std::vector<std::string> names;

    names.reserve(map.scenes.size());

    std::ranges::transform(
        map.scenes, std::back_inserter(names),
        [](const play::scene &scene_data) { return scene_data.name; });

    return names;
}

bool session::script_playing() const {
    return server_state != nullptr && server_state->script_playback.active;
}

std::string session::script_playing_name() const {
    if (server_state == nullptr || !server_state->script_playback.active) {
        return {};
    }

    return server_state->script_playback.name;
}

void session::submit_script_add(std::string_view name) {
    if (!script_available() || !admin_logged) {
        return;
    }

    server_detail::script_add(*server_state, name);
}

void session::submit_script_remove(std::string_view name) {
    if (!script_available() || !admin_logged) {
        return;
    }

    server_detail::script_remove(*server_state, name);
}

void session::submit_script_play(std::string_view name,
                                 std::optional<int> teleport_scene) {
    if (!script_available() || !admin_logged) {
        return;
    }

    server_detail::script_play(*server_state, name, teleport_scene);
}

void session::submit_script_stop() {
    if (!script_available() || !admin_logged) {
        return;
    }

    server_detail::script_stop(*server_state, false);
}
} // namespace manotete::game::net
