#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/session.h"

namespace manotete::game::core {
namespace {
/// The map the room opens, matched by its display name the way the map card
/// shows it, then by id so a copied id also works. Several maps under one name
/// resolve to the one whose id was given, or else the first by id, and say so.
std::optional<std::size_t> find_map(const state &game, std::string_view query) {
    const std::vector<data::map> &maps = game.data->maps();
    const std::string folded = data::name_folded(query);

    std::vector<std::size_t> named;

    std::ranges::copy_if(
        std::views::iota(std::size_t{0}, maps.size()),
        std::back_inserter(named), [&maps, &folded](std::size_t index) {
            return data::name_folded(maps.at(index).name) == folded;
        });

    if (named.size() == 1) {
        return named.front();
    }

    if (named.size() > 1) {
        std::size_t chosen = named.front();

        for (const std::size_t index : named) {
            if (maps.at(index).id == query) {
                chosen = index;
                break;
            }

            if (maps.at(index).id < maps.at(chosen).id) {
                chosen = index;
            }
        }

        engine::core::log_warning(engine::i18n::key::cliMapAmbiguous,
                                  std::string(query).c_str(),
                                  maps.at(chosen).id.c_str());

        return chosen;
    }

    const auto found = std::ranges::find(maps, query, &data::map::id);

    if (found == maps.end()) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(found - maps.begin());
}

/// Copies the saved new-game options into the host's room form, mirroring what
/// the new game screen would have passed to the room it started.
void fill_room(state &game, std::size_t map_index) {
    lobby_state &lobby = game.lobby;
    const data::map &map_data = game.data->maps().at(map_index);

    const std::string room_name = game.settings.lobby_room_name.empty()
                                      ? map_data.name
                                      : game.settings.lobby_room_name;

    SDL_strlcpy(lobby.room_name.data(), room_name.c_str(),
                lobby.room_name.size());

    SDL_strlcpy(lobby.admin_password.data(),
                game.settings.lobby_admin_password.c_str(),
                lobby.admin_password.size());

    lobby.capacity = SDL_clamp(game.settings.lobby_capacity, 1,
                               static_cast<int>(net::max_players));

    lobby.port = game.settings.lobby_port;
    lobby.map_index = map_index;
    lobby.map_selected = true;
    lobby.host_roles = game.settings.lobby_host_roles;
    lobby.bots = game.settings.bots;

    for (const core::lobby_role &saved : game.settings.lobby_roles) {
        for (const data::character &character_data : game.data->characters()) {
            if (character_data.id != saved.character_id) {
                continue;
            }

            host_role role;
            role.character_id = saved.character_id;
            role.unique = saved.unique;
            lobby.prepared_roles.push_back(std::move(role));

            break;
        }
    }
}

/// Decides the room's speech stages. A headless room has no local inference,
/// so a stage runs only through its online API, and a stage whose configuration
/// is incomplete is disabled with a warning instead of falling back.
void apply_voice(net::session_config &config, const state &game) {
    const std::string online_tts_key = engine::online::resolve_api_key({
        .provider = game.settings.online_tts_provider,
        .key = game.settings.online_tts_key,
    });

    const std::string online_mt_key = engine::online::resolve_api_key({
        .provider = game.settings.online_mt_provider,
        .key = game.settings.online_mt_key,
    });

    const bool online_tts_ready =
        !online_tts_key.empty() && !game.settings.online_tts_model.empty();

    const bool online_mt_ready =
        !online_mt_key.empty() && !game.settings.online_mt_model.empty();

    if (game.settings.voice_synthesis && !online_tts_ready) {
        engine::core::log_warning(engine::i18n::key::cliVoiceNoInference);
    }

    const bool voice_synthesis =
        game.settings.voice_synthesis && online_tts_ready;

    const bool mt_wanted = voice_synthesis && game.settings.voice_translation;

    if (mt_wanted && (!game.settings.online_mt || !online_mt_ready)) {
        engine::core::log_warning(engine::i18n::key::cliTranslationNoInference);
    }

    const bool voice_translation =
        mt_wanted && game.settings.online_mt && online_mt_ready;

    config.voice_synthesis = voice_synthesis;
    config.voice_translation = voice_translation;
    config.voice_backend.tts_online = voice_synthesis;
    config.voice_backend.mt_online = voice_translation;

    config.voice_backend.online.tts_provider =
        game.settings.online_tts_provider;

    config.voice_backend.online.tts_key = online_tts_key;
    config.voice_backend.online.tts_model = game.settings.online_tts_model;
    config.voice_backend.online.mt_provider = game.settings.online_mt_provider;
    config.voice_backend.online.mt_key = online_mt_key;
    config.voice_backend.online.mt_model = game.settings.online_mt_model;
}

/// Tells every guest why the served room is going away before the session is
/// torn down, because only a closed socket would reach them afterwards.
void close_served_room(state &game, std::string_view reason_key) {
    if (game.session == nullptr || game.session->server_state == nullptr) {
        return;
    }

    net::close_room(*game.session->server_state, reason_key);
}
} // namespace

struct headless_server::impl {
    state_handle game = open_headless_state();
    bool ready_logged = false;
    bool failed = false;
};

headless_server::headless_server() : impl_(std::make_unique<impl>()) {}

headless_server::~headless_server() = default;

bool headless_server::open(std::string_view map_query) {
    state &game = *impl_->game;

    try {
        load_user_data(game);
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }

    const std::optional<std::size_t> map_index = find_map(game, map_query);

    if (!map_index) {
        engine::core::log_error(engine::i18n::key::cliMapMissing,
                                std::string(map_query).c_str());

        return false;
    }

    const data::map &map_data = game.data->maps().at(*map_index);

    if (map_data.scenes.empty()) {
        engine::core::log_error(engine::i18n::key::cliMapNoScenes,
                                map_data.name.c_str());

        return false;
    }

    if (game.settings.lobby_port < 1 || game.settings.lobby_port > 65535) {
        engine::core::log_error(engine::i18n::key::errPortInvalid);
        return false;
    }

    if (game.settings.lobby_room_name.empty()) {
        engine::core::log_warning(engine::i18n::key::cliRoomNameFallback,
                                  map_data.name.c_str());
    }

    fill_room(game, *map_index);

    net::session_config config;
    config.host = true;
    config.serve_only = true;
    config.room_name = game.lobby.room_name.data();
    config.capacity = game.lobby.capacity;
    config.admin_password = game.lobby.admin_password.data();
    config.port = static_cast<std::uint16_t>(game.lobby.port);
    config.map_index = game.lobby.map_index;
    config.host_roles = game.lobby.host_roles;
    config.bots = game.lobby.bots;
    config.bots_provider = game.settings.bots_provider;
    config.bots_model = game.settings.bots_model;

    config.bots_key = engine::online::resolve_api_key({
        .provider = game.settings.bots_provider,
        .key = game.settings.bots_key,
    });

    apply_voice(config, game);

    try {
        game.session = std::make_unique<net::session>(game, config);
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }

    return true;
}

bool headless_server::tick() {
    net::session *current = impl_->game->session.get();

    if (current == nullptr) {
        return false;
    }

    current->update();
    current->flush();

    if (!impl_->ready_logged && current->current_stage == net::stage::Serving) {
        impl_->ready_logged = true;

        engine::core::log_info(
            engine::i18n::key::cliServerReady, current->room_name.c_str(),
            current->map_name.c_str(),
            static_cast<unsigned long long>(current->listen_port));
    }

    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            close_served_room(*impl_->game, engine::i18n::key::netServerClosed);
            return false;
        }
    }

    if (current->current_stage == net::stage::Closed) {
        impl_->failed = !current->error.empty();
        close_served_room(*impl_->game, engine::i18n::key::netServerClosed);
        return false;
    }

    return true;
}

bool headless_server::failed() const { return impl_->failed; }
} // namespace manotete::game::core
