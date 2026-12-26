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
#include "manotete/game/core/game.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/session.h"

namespace manotete::game::core {
namespace {
std::optional<std::size_t> find_map(const game &runtime,
                                    std::string_view query) {
    const std::vector<data::map> &maps = runtime.data()->maps();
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
} // namespace

struct headless_server::impl {
    state_handle game = open_headless_state();
    bool ready_logged = false;
    bool failed = false;

    /// Mirrors the saved online voice settings into the room's session config,
    /// so a headless host serves exactly the speech stage the desktop one
    /// would.
    /// @param config Caller-owned session config the resolved stage fills.
    /// @param runtime Read-only game whose saved settings are mirrored.
    /// @throws std::bad_alloc when resolving or logging allocates.
    static void apply_voice(net::session_config &config,
                            const class game &runtime) {
        const settings &saved = runtime.settings();

        const std::string online_tts_key = engine::online::resolve_api_key({
            .provider = saved.online_tts_provider,
            .key = saved.online_tts_key,
        });

        const std::string online_mt_key = engine::online::resolve_api_key({
            .provider = saved.online_mt_provider,
            .key = saved.online_mt_key,
        });

        const bool online_tts_ready =
            !online_tts_key.empty() && !saved.online_tts_model.empty();

        const bool online_mt_ready =
            !online_mt_key.empty() && !saved.online_mt_model.empty();

        if (saved.voice_synthesis && !online_tts_ready) {
            engine::core::log_warning(engine::i18n::key::cliVoiceNoInference);
        }

        const bool voice_synthesis = saved.voice_synthesis && online_tts_ready;
        const bool mt_wanted = voice_synthesis && saved.voice_translation;

        if (mt_wanted && (!saved.online_mt || !online_mt_ready)) {
            engine::core::log_warning(
                engine::i18n::key::cliTranslationNoInference);
        }

        const bool voice_translation =
            mt_wanted && saved.online_mt && online_mt_ready;

        config.voice_synthesis = voice_synthesis;
        config.voice_translation = voice_translation;
        config.voice_backend.tts_online = voice_synthesis;
        config.voice_backend.mt_online = voice_translation;

        config.voice_backend.online.tts_provider = saved.online_tts_provider;
        config.voice_backend.online.tts_key = online_tts_key;
        config.voice_backend.online.tts_model = saved.online_tts_model;
        config.voice_backend.online.mt_provider = saved.online_mt_provider;
        config.voice_backend.online.mt_key = online_mt_key;
        config.voice_backend.online.mt_model = saved.online_mt_model;
    }
};

headless_server::headless_server() : impl_(std::make_unique<impl>()) {}

headless_server::~headless_server() = default;

bool headless_server::open(std::string_view map_query) {
    game &runtime = *impl_->game;

    try {
        runtime.load_user_data();
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }

    const std::optional<std::size_t> map_index = find_map(runtime, map_query);

    if (!map_index) {
        engine::core::log_error(engine::i18n::key::cliMapMissing,
                                std::string(map_query).c_str());

        return false;
    }

    const data::map &map_data = runtime.data()->maps().at(*map_index);

    if (map_data.scenes.empty()) {
        engine::core::log_error(engine::i18n::key::cliMapNoScenes,
                                map_data.name.c_str());

        return false;
    }

    if (runtime.settings().lobby_port < 1 ||
        runtime.settings().lobby_port > 65535) {
        engine::core::log_error(engine::i18n::key::errPortInvalid);
        return false;
    }

    if (runtime.settings().lobby_room_name.empty()) {
        engine::core::log_warning(engine::i18n::key::cliRoomNameFallback,
                                  map_data.name.c_str());
    }

    core::lobby_form::fill_room(runtime, *map_index);

    const lobby_state &lobby = runtime.lobby().state();
    const settings &saved = runtime.settings();

    net::session_config config;
    config.host = true;
    config.serve_only = true;
    config.room_name = lobby.room_name.data();
    config.capacity = lobby.capacity;
    config.admin_password = lobby.admin_password.data();
    config.port = static_cast<std::uint16_t>(lobby.port);
    config.map_index = lobby.map_index;
    config.host_roles = lobby.host_roles;
    config.bots = lobby.bots;
    config.bots_provider = saved.bots_provider;
    config.bots_model = saved.bots_model;

    config.bots_key = engine::online::resolve_api_key({
        .provider = saved.bots_provider,
        .key = saved.bots_key,
    });

    impl::apply_voice(config, runtime);

    try {
        runtime.set_session(std::make_unique<net::session>(runtime, config));
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }

    return true;
}

bool headless_server::tick() {
    net::session *current = impl_->game->session();

    if (current == nullptr) {
        return false;
    }

    current->update();
    current->flush();

    if (!impl_->ready_logged &&
        current->context().current_stage == net::stage::Serving) {
        impl_->ready_logged = true;

        engine::core::log_info(
            engine::i18n::key::cliServerReady,
            current->room().room_name.c_str(), current->room().map_name.c_str(),
            static_cast<unsigned long long>(current->context().listen_port));
    }

    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            impl_->game->close_served_room(engine::i18n::key::netServerClosed);
            return false;
        }
    }

    if (current->context().current_stage == net::stage::Closed) {
        impl_->failed = !current->context().error.empty();
        impl_->game->close_served_room(engine::i18n::key::netServerClosed);
        return false;
    }

    return true;
}

bool headless_server::failed() const { return impl_->failed; }
} // namespace manotete::game::core
