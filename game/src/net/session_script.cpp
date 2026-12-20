#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
bool session::script_available() const {
    if (host) {
        return server_state != nullptr;
    }

    return client != nullptr && welcome_received &&
           current_stage != stage::Idle && current_stage != stage::Connecting &&
           current_stage != stage::Closed;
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

    if (host) {
        if (server_state == nullptr) {
            return entries;
        }

        entries.reserve(server_state->scripts.size());

        for (const server_script &published : server_state->scripts) {
            play::script_entry entry;

            entry.name = published.name;
            entry.scenes = published.scenes;
            entry.lines = published.lines;
            entry.added = true;
            entry.uploading = !published.published;
            entry.published = published.published && published.pending == 0;

            entry.synced = entry.published && server_detail::script_ready(
                                                  *server_state, published);

            entries.push_back(std::move(entry));
        }

        return entries;
    }

    entries.reserve(room_scripts.size() + pending_script_uploads.size());

    for (const message_script_entry &row : room_scripts) {
        const std::string_view name = wire_text(row.name);

        if (name.empty()) {
            continue;
        }

        play::script_entry entry;
        entry.name.assign(name);
        entry.scenes = row.scenes;
        entry.lines = row.lines;
        entry.added = true;
        entry.uploading = row.uploading != 0;
        entry.published = row.published != 0;
        entry.synced = row.synced != 0;
        entries.push_back(std::move(entry));
    }

    for (const pending_script_upload &upload : pending_script_uploads) {
        if (!upload.active) {
            continue;
        }

        const bool listed = std::ranges::any_of(
            entries, [&upload](const play::script_entry &entry) {
                return entry.name == upload.name;
            });

        if (listed) {
            continue;
        }

        play::script_entry entry;
        entry.name = upload.name;
        entry.scenes = upload.scenes;
        entry.lines = upload.lines;
        entry.added = true;
        entry.uploading = true;
        entries.push_back(std::move(entry));
    }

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
    if (host) {
        return server_state != nullptr && server_state->script_playback.active;
    }

    return script.active;
}

std::string session::script_playing_name() const {
    if (host) {
        if (server_state == nullptr || !server_state->script_playback.active) {
            return {};
        }

        return server_state->script_playback.name;
    }

    return script.active ? script.name : std::string{};
}

void session::submit_script_add(std::string_view name) {
    if (!script_available() || !admin_logged) {
        return;
    }

    if (host) {
        if (server_state == nullptr) {
            return;
        }

        server_detail::script_add(*server_state, name);
        return;
    }

    submit_room_script_add(*this, name);
}

void session::submit_script_remove(std::string_view name) {
    if (!script_available() || !admin_logged) {
        return;
    }

    if (host) {
        if (server_state != nullptr) {
            server_detail::script_remove(*server_state, name);
        }

        return;
    }

    message_script_remove message{};
    wire_copy(message.name, name);
    client_send(*this, msg::ScriptRemove, &message, sizeof(message));
}

void session::submit_script_play(std::string_view name,
                                 std::optional<int> teleport_scene) {
    if (!script_available() || !admin_logged) {
        return;
    }

    if (host) {
        if (server_state != nullptr) {
            server_detail::script_play(*server_state, name, teleport_scene);
        }

        return;
    }

    message_script_play message{};
    wire_copy(message.name, name);

    if (teleport_scene.has_value()) {
        message.has_teleport = 1;
        message.teleport_scene = static_cast<std::int32_t>(*teleport_scene);
    }

    client_send(*this, msg::ScriptPlay, &message, sizeof(message));
}

void session::submit_script_stop() {
    if (!script_available() || !admin_logged) {
        return;
    }

    if (host) {
        if (server_state != nullptr) {
            server_detail::script_stop(*server_state, false);
        }

        return;
    }

    message_script_stop message{};
    client_send(*this, msg::ScriptStop, &message, sizeof(message));
}

std::uint64_t session::script_feedback_generation() const {
    return script_feedback_seq;
}

std::string session::script_feedback_text() const {
    if (script_feedback_key.empty()) {
        return {};
    }

    return std::string(engine::i18n::tr(script_feedback_key));
}
} // namespace manotete::game::net
