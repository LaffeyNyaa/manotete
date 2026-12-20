#include "manotete/game/net/session.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t chat_timeout_ms = 3000;
constexpr std::uint64_t connect_timeout_ms = 8000;

/// How long to wait after entering the room before reporting a thumbnail the
/// catalog never carried.
constexpr std::uint64_t thumbnail_grace_ms = 10000;

void send_ready(session &session_data) {
    session_data.ready_sent = true;
    session_data.loading_step = loading_phase::Wait;

    session_data.wait_reason = accept_wait::None;
    session_data.wait_player = 0;
    session_data.wait_missing = 0;
    session_data.wait_status_received = false;

    const std::uint32_t empty = 0;
    client_send(session_data, msg::Ready, &empty, sizeof(empty));
}

/// Tells the server this client counts as a member. The message waits for the
/// Welcome that carries the player id, so it can be queued every frame until
/// that arrives and is sent exactly once afterwards.
void try_send_join(session &session_data) {
    if (!session_data.joined || session_data.join_sent ||
        session_data.self_id == 0) {
        return;
    }

    session_data.join_sent = true;

    const std::uint32_t empty = 0;
    client_send(session_data, msg::Join, &empty, sizeof(empty));
}

void advance_history_voice(session &session_data) {
    play::history_voice_playback &voice = session_data.history_voice;

    if (!voice.playing || voice.loading || voice.end_ms == 0) {
        return;
    }

    if (static_cast<std::uint64_t>(SDL_GetTicks()) < voice.end_ms) {
        return;
    }

    session_data.stop_history_voice();
}

/// Drains both network directions into the shared event handler.
void poll_events(session &session_data) {
    if (session_data.server) {
        session_data.server->poll([&session_data](
                                      engine::network::event_kind kind,
                                      std::uint32_t peer, std::uint32_t type,
                                      const void *data, std::size_t size) {
            handle_net_event(session_data, true, kind, peer, type, data, size);
        });
    }

    if (session_data.client) {
        session_data.client->poll([&session_data](
                                      engine::network::event_kind kind,
                                      std::uint32_t peer, std::uint32_t type,
                                      const void *data, std::size_t size) {
            handle_net_event(session_data, false, kind, peer, type, data, size);
        });
    }
}

/// Pumps the library scan and the resource cache, re-resolving entries when
/// either just changed what the machine holds.
void pump_library(session &session_data) {
    if (session_data.library) {
        session_data.library->pump();

        if (!session_data.library_resolved && session_data.library->ready()) {
            session_data.library_resolved = true;

            session_data.resolved_entries =
                session_data.resources->entries().size();

            resolve_library_entries(session_data);
        }
    }

    session_data.resources->pump();

    if (session_data.library_resolved &&
        session_data.resolved_entries !=
            session_data.resources->entries().size()) {
        session_data.resolved_entries =
            session_data.resources->entries().size();

        resolve_library_entries(session_data);
    }
}

/// A voice service that died at runtime leaves synthesis on forever otherwise,
/// so one failure switch turns the whole pipeline off and re-announces the
/// room's capability.
void watch_voice_failure(session &session_data) {
    if (!session_data.host || !session_data.voice_synthesis ||
        !session_data.voice ||
        session_data.voice->state() != assets::voice_state::Failed) {
        return;
    }

    session_data.voice_synthesis = false;
    session_data.voice_translation = false;

    if (session_data.server_state) {
        refresh_room(*session_data.server_state);
    }
}

/// Advances the per-player load tasks and hands over to the voice clone queue
/// once every texture and asset the room needs is resident.
void finish_loading(session &session_data) {
    if (session_data.load_task < session_data.load_tasks) {
        run_load_task(session_data);
        return;
    }

    if (session_data.ready_sent ||
        (session_data.game->assets != nullptr &&
         session_data.game->assets->pending() != 0)) {
        return;
    }

    voice_prep_queue(session_data);

    if (voice_prep_waiting(session_data)) {
        session_data.loading_step = loading_phase::VoiceClone;
    } else {
        send_ready(session_data);
    }
}

/// Runs one slice of the loading pipeline: uploads and downloads first, then
/// the phase machine of the frame's own step budget.
void advance_loading(session &session_data, std::uint64_t now) {
    pump_offers(session_data);
    send_upload_chunks(session_data);
    request_downloads(session_data, false);
    report_catalog_state(session_data);

    const engine::core::const_byte_span thumbnail =
        std::as_bytes(std::span(session_data.thumbnail_hash));

    if (session_data.has_thumbnail_hash && !session_data.thumbnail_warned &&
        session_data.catalog_complete &&
        now - session_data.connect_started > thumbnail_grace_ms &&
        !session_data.resources->find_hash(thumbnail).has_value()) {
        session_data.thumbnail_warned = true;
        engine::core::log_warning(engine::i18n::key::logThumbnailMissing);
    }

    if (session_data.loading_step == loading_phase::Sync) {
        if (session_data.catalog_complete && session_data.uploads_done &&
            session_data.resources->missing_count() == 0) {
            session_data.loading_step = loading_phase::Load;
            session_data.load_task = 0;

            session_data.load_tasks =
                static_cast<std::uint32_t>(session_data.players.size()) + 1U;
        }

        return;
    }

    if (session_data.loading_step == loading_phase::Load) {
        finish_loading(session_data);
        return;
    }

    if (session_data.loading_step == loading_phase::VoiceClone &&
        !voice_prep_waiting(session_data)) {
        send_ready(session_data);
    }
}
} // namespace

void session::update() {
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (last_ticks == 0) {
        last_ticks = now;
    }

    delta_time = static_cast<float>(now - last_ticks) / 1000.0F;

    delta_time = std::min(delta_time, 0.25F);

    last_ticks = now;

    poll_events(*this);
    pump_library(*this);

    pump_upload_request(*this);

    if (host && server_state) {
        net::update(*server_state);
    }

    if (current_stage == stage::Closed) {
        return;
    }

    if (loading_step == loading_phase::StartServer) {
        advance_boot(*this);

        if (current_stage == stage::Closed) {
            return;
        }
    }

    if (!serve_only && current_stage == stage::Connecting &&
        !welcome_received && now - connect_started > connect_timeout_ms) {
        set_error(*this, engine::i18n::key::netConnectServerFailed);
        return;
    }

    watch_voice_failure(*this);

    if (current_stage == stage::Loading) {
        advance_loading(*this, now);
    } else if (current_stage == stage::Playing) {
        // A bot added from this machine's library queues its files while the
        // room already plays, so the offer pump must keep running here too;
        // without it the queue would never drain and the bot would wait for
        // its resources forever.
        pump_script_uploads(*this);
        pump_offers(*this);

        request_downloads(*this, false);
        report_catalog_state(*this);
        refresh_runtime(*this);
        voice_prep_queue(*this);
        send_upload_chunks(*this);
    } else if (current_stage == stage::Preview) {
        try_send_join(*this);
        try_send_claim(*this);
        pump_offers(*this);
        send_upload_chunks(*this);

        refresh_role_previews(*this);
        request_downloads(*this, true);
    } else if (current_stage == stage::Serving) {
        serve_room(*this);
        refresh_runtime(*this);
        voice_prep_queue(*this);
        send_upload_chunks(*this);
    }

    if (chat_pending && now - chat_sent_ticks > chat_timeout_ms) {
        chat_pending = false;
    }

    update_speed(*this, now);
    play::update_sprite_targets(*this);
    play::update_animations(*this, delta_time);
    advance_history_voice(*this);
    update_progress(*this);
}

void session::flush() const {
    if (server) {
        server->flush();
    }

    if (client) {
        client->flush();
    }
}

session::session(core::state &game_state, const session_config &config)
    : game(&game_state), host(config.host),
      serve_only(host && config.serve_only), map_index(config.map_index),
      connect_started(static_cast<std::uint64_t>(SDL_GetTicks())),
      listen_port(config.port), join_host(config.join_host),
      join_port(config.join_port), voice_backend(config.voice_backend),
      host_roles(config.host_roles), bots_allowed(config.bots),
      bots_provider(config.bots_provider), bots_model(config.bots_model),
      bots_key(config.bots_key), admin_password(config.admin_password),
      last_reported_missing(0xFFFFFFFFU), current_stage(stage::Connecting),
      last_ticks(connect_started), speed_ticks(connect_started) {
    capacity = static_cast<std::uint32_t>(
        SDL_clamp(config.capacity, 1, static_cast<int>(max_players)));

    voice_synthesis = config.voice_synthesis;
    voice_translation = config.voice_synthesis && config.voice_translation;
    room_name = config.room_name;

    if (host && map_index < game_state.data->maps().size()) {
        const auto &source_map = game_state.data->maps().at(map_index);
        map_id = source_map.id;
        map_name = source_map.name;
    }

    hashes = std::make_unique<engine::core::task_pool>(2);

    resources = std::make_unique<resource_store>(game_state.data->user_dir(),
                                                 hashes.get());

    // A room only matches its catalog against this machine's library, so a
    // headless server skips the scan and its worker.
    if (!serve_only) {
        library =
            std::make_unique<data::library_index>(game_state.data->user_dir());

        library->start();
    }

    if (!serve_only) {
        client = std::make_unique<engine::network::host>();
    }

    if (host) {
        server = std::make_unique<engine::network::host>();
    }
}

session::~session() {
    session::stop_history_voice();

    if (server) {
        server->disconnect_all();
    }

    if (client) {
        client->disconnect_all();
    }

    if (voice) {
        voice->stop();
    }

    library.reset();
    hashes.reset();
    clear_script_uploads(*this);

    {
        const std::scoped_lock lock(offer_mutex);
        offer_done.clear();
    }

    {
        const std::scoped_lock lock(boot_mutex);
        boot_done.clear();
    }

    offer_queue.clear();
    offer_running.clear();
    boot_hash_paths.clear();

    server_state.reset();

    for (session_player &player : players) {
        release_character(*this, player);
    }

    map_clear(map);
}
} // namespace manotete::game::net
