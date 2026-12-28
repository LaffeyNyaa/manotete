#include "manotete/game/core/lobby_form.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::core {
namespace {
bool matches(const std::string &value, std::string_view expected) {
    return std::string_view(value) == expected;
}
} // namespace

struct lobby_form::impl {
    lobby_state lobby;

    impl() = default;

    bool remap_lobby_character(std::string_view old_id, std::string_view new_id,
                               settings &saved) {
        if (old_id == new_id) {
            return false;
        }

        bool changed = false;

        if (matches(saved.lobby_character_id, old_id)) {
            saved.lobby_character_id = std::string(new_id);
            changed = true;
        }

        for (lobby_role &role : saved.lobby_roles) {
            if (matches(role.character_id, old_id)) {
                role.character_id = std::string(new_id);
                changed = true;
            }
        }

        for (host_role &role : lobby.prepared_roles) {
            if (matches(role.character_id, old_id)) {
                role.character_id = std::string(new_id);
            }
        }

        return changed;
    }

    void fill_from_settings(const settings &saved,
                            std::string_view default_room_name) {
        if (!saved.lobby_room_name.empty()) {
            SDL_strlcpy(lobby.room_name.data(), saved.lobby_room_name.c_str(),
                        lobby.room_name.size());
        } else {
            net::wire_writer{lobby.room_name}.copy(default_room_name);
        }

        lobby.capacity = SDL_clamp(saved.lobby_capacity, 1,
                                   static_cast<int>(net::max_players));

        SDL_strlcpy(lobby.admin_password.data(),
                    saved.lobby_admin_password.c_str(),
                    lobby.admin_password.size());

        lobby.port = saved.lobby_port >= 1 && saved.lobby_port <= 65535
                         ? saved.lobby_port
                         : 13131;

        SDL_strlcpy(lobby.join_address.data(), "127.0.0.1:13131",
                    lobby.join_address.size());
    }

    void store_to_settings(settings &saved,
                           const std::vector<data::character> &characters,
                           std::string_view nickname) const {
        saved.lobby_host_roles = lobby.host_roles;
        saved.bots = lobby.bots;
        saved.lobby_roles.clear();

        std::ranges::transform(lobby.prepared_roles,
                               std::back_inserter(saved.lobby_roles),
                               [](const host_role &entry) {
                                   lobby_role stored;
                                   stored.character_id = entry.character_id;
                                   stored.unique = entry.unique;
                                   return stored;
                               });

        if (lobby.room_name.at(0) == '\0') {
            return;
        }

        saved.lobby_room_name = lobby.room_name.data();
        saved.lobby_capacity = lobby.capacity;
        saved.lobby_admin_password = lobby.admin_password.data();
        saved.lobby_port = lobby.port;

        if (lobby.character_index < characters.size()) {
            saved.lobby_character_id = characters.at(lobby.character_index).id;
        }

        saved.nickname = std::string(nickname);
    }
};

lobby_form::lobby_form([[maybe_unused]] game &owner)
    : impl_(std::make_unique<impl>()) {}

lobby_form::~lobby_form() = default;

void lobby_form::assign_lobby_roles(
    const std::vector<lobby_role> &saved,
    const std::vector<data::character> &characters,
    std::vector<host_role> &roles) {
    for (const lobby_role &entry : saved) {
        const auto found = std::ranges::find(characters, entry.character_id,
                                             &data::character::id);

        if (found == characters.end()) {
            continue;
        }

        host_role role;
        role.character_id = entry.character_id;
        role.unique = entry.unique;
        roles.push_back(std::move(role));
    }
}

bool lobby_form::remap_lobby_character(std::string_view old_id,
                                       std::string_view new_id,
                                       settings &saved) {
    return impl_->remap_lobby_character(old_id, new_id, saved);
}

void lobby_form::fill_from_settings(const settings &saved,
                                    std::string_view default_room_name) {
    impl_->fill_from_settings(saved, default_room_name);
}

void lobby_form::store_to_settings(
    settings &saved, const std::vector<data::character> &characters,
    std::string_view nickname) const {
    impl_->store_to_settings(saved, characters, nickname);
}

lobby_state &lobby_form::state() { return impl_->lobby; }

const lobby_state &lobby_form::state() const { return impl_->lobby; }

void lobby_form::fill_room(game &runtime, std::size_t map_index) {
    lobby_state &lobby = runtime.lobby().state();
    const data::map &map_data = runtime.data()->maps().at(map_index);
    const settings &saved = runtime.settings();

    const std::string room_name =
        saved.lobby_room_name.empty() ? map_data.name : saved.lobby_room_name;

    SDL_strlcpy(lobby.room_name.data(), room_name.c_str(),
                lobby.room_name.size());

    SDL_strlcpy(lobby.admin_password.data(), saved.lobby_admin_password.c_str(),
                lobby.admin_password.size());

    lobby.capacity =
        SDL_clamp(saved.lobby_capacity, 1, static_cast<int>(net::max_players));

    lobby.port = saved.lobby_port;
    lobby.map_index = map_index;
    lobby.map_selected = true;
    lobby.host_roles = saved.lobby_host_roles;
    lobby.bots = saved.bots;

    lobby_form::assign_lobby_roles(
        saved.lobby_roles, runtime.data()->characters(), lobby.prepared_roles);
}
} // namespace manotete::game::core
