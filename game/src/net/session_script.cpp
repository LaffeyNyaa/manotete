#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/net/script_host.h"
#include "mano/game/net/server.h"
#include "mano/game/net/session.h"

namespace mano::game::net {

bool session::script_available() const {
    return host && server_state != nullptr;
}

std::vector<std::string> session::script_library() const {
    std::vector<std::string> names;

    if (!script_available() || !admin_logged || game == nullptr ||
        game->data == nullptr) {
        return names;
    }

    for (const data::script_document &script : game->data->scripts()) {
        names.push_back(script.name);
    }

    return names;
}

std::vector<play::script_entry> session::script_added() const {
    std::vector<play::script_entry> entries;

    if (!script_available() || !admin_logged) {
        return entries;
    }

    const bool synced = server_detail::scripts_ready(*server_state);

    for (const server_script &script : server_state->scripts) {
        play::script_entry entry;

        entry.name = script.name;
        entry.scenes = script.scenes;
        entry.lines = script.lines;
        entry.added = true;
        entry.published = script.published && script.pending == 0;
        entry.synced = entry.published && synced;

        entries.push_back(std::move(entry));
    }

    return entries;
}

std::vector<std::string> session::script_teleport_scenes() const {
    std::vector<std::string> names;

    for (const play::scene &scene_data : map.scenes) {
        names.push_back(scene_data.name);
    }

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

void session::submit_script_play(std::string_view name, int teleport_scene) {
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

} // namespace mano::game::net
