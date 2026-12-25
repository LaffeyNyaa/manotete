#include "manotete/game/net/session.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/session_boot.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_commands.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_downloads.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_load.h"
#include "manotete/game/net/session_loading.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/net/session_messages_catalog.h"
#include "manotete/game/net/session_messages_room.h"
#include "manotete/game/net/session_messages_voice.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/net/session_resources.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/net/session_voice.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net {
using json = nlohmann::ordered_json;

struct session::impl {
    session_context context;
    play::room_view room_view;
    session_boot boot;
    session_resources resources;
    session_voice voice;
    session_bots bots;
    session_scripts scripts;
    session_loading loading;
    session_messages messages;
    session_commands commands;
    session_room room_ops;
    session_net net_ops;
    session_downloads downloads;
    session_load load;
    class voice_prep voice_prep;
    session_messages_room message_room;
    session_messages_catalog message_catalog;
    session_messages_voice message_voice;
    session_items item_ops;

    explicit impl(session &owner);
};

session::impl::impl(session &owner)
    : boot{owner}, resources{owner}, voice{owner}, bots{owner}, scripts{owner},
      loading{owner}, messages{owner}, commands{owner}, room_ops{owner},
      net_ops{owner}, downloads{owner}, load{owner}, voice_prep{owner},
      message_room{owner}, message_catalog{owner}, message_voice{owner},
      item_ops{owner} {
    (void)owner;
    context.room = &room_view.data();
}

[[nodiscard]] std::optional<int> session::active_download_index() const {
    return downloads().active_download_index();
}

[[nodiscard]] bool session::admin_available() const {
    return commands().admin_available();
}

namespace {
constexpr std::uint64_t chat_timeout_ms = 3000;
constexpr std::uint64_t connect_timeout_ms = 8000;

/// How long to wait after entering the room before reporting a thumbnail the
/// catalog never carried.
constexpr std::uint64_t thumbnail_grace_ms = 10000;
} // namespace

void session::send_ready() {
    impl_->context.ready_sent = true;
    impl_->context.loading_step = loading_phase::Wait;

    impl_->context.wait_reason = accept_wait::None;
    impl_->context.wait_player = 0;
    impl_->context.wait_missing = 0;
    impl_->context.wait_status_received = false;

    const std::uint32_t empty = 0;
    client_send(msg::Ready, &empty, sizeof(empty));
}

void session::try_send_join() {
    if (!impl_->context.joined || impl_->context.join_sent ||
        impl_->context.room->self_id == 0) {
        return;
    }

    impl_->context.join_sent = true;

    const std::uint32_t empty = 0;
    client_send(msg::Join, &empty, sizeof(empty));
}

void session::advance_history_voice() {
    play::history_voice_playback &voice = impl_->context.history_voice;

    if (!voice.playing || voice.loading || voice.end_ms == 0) {
        return;
    }

    if (static_cast<std::uint64_t>(SDL_GetTicks()) < voice.end_ms) {
        return;
    }

    stop_history_voice();
}

/// Drains both network directions into the shared event handler.
void session::poll_events() {
    if (impl_->context.server) {
        impl_->context.server->poll(
            [this](engine::network::event_kind kind, std::uint32_t peer,
                   std::uint32_t type, const void *data, std::size_t size) {
                handle_net_event(true, kind, peer, type, data, size);
            });
    }

    if (impl_->context.client) {
        impl_->context.client->poll(
            [this](engine::network::event_kind kind, std::uint32_t peer,
                   std::uint32_t type, const void *data, std::size_t size) {
                handle_net_event(false, kind, peer, type, data, size);
            });
    }
}

/// Pumps the library scan and the resource cache, re-resolving entries when
/// either just changed what the machine holds.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void session::pump_library() {
    if (impl_->context.library) {
        impl_->context.library->pump();

        if (!impl_->context.library_resolved &&
            impl_->context.library->ready()) {
            impl_->context.library_resolved = true;

            impl_->context.resolved_entries =
                impl_->context.resources->entries().size();

            resolve_library_entries();
        }
    }

    impl_->context.resources->pump();

    if (impl_->context.library_resolved &&
        impl_->context.resolved_entries !=
            impl_->context.resources->entries().size()) {
        impl_->context.resolved_entries =
            impl_->context.resources->entries().size();

        resolve_library_entries();
    }
}

/// A voice service that died at runtime leaves synthesis on forever otherwise,
/// so one failure switch turns the whole pipeline off and re-announces the
/// room's capability.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void session::watch_voice_failure() {
    if (!impl_->context.host || !impl_->context.room->voice_synthesis ||
        !impl_->context.voice ||
        impl_->context.voice->state() != assets::voice_state::Failed) {
        return;
    }

    impl_->context.room->voice_synthesis = false;
    impl_->context.room->voice_translation = false;

    if (impl_->context.server_state) {
        impl_->context.server_state->refresh_room();
    }
}

/// Advances the per-player load tasks and hands over to the voice clone queue
/// once every texture and asset the room needs is resident.
void session::finish_loading() {
    if (impl_->context.load_task < impl_->context.load_tasks) {
        run_load_task();
        return;
    }

    if (impl_->context.ready_sent ||
        (impl_->context.game->assets() != nullptr &&
         impl_->context.game->assets()->pending() != 0)) {
        return;
    }

    voice_prep_queue();

    if (voice_prep_waiting()) {
        impl_->context.loading_step = loading_phase::VoiceClone;
    } else {
        send_ready();
    }
}

/// Runs one slice of the loading pipeline: uploads and downloads first, then
/// the phase machine of the frame's own step budget.
/// @param now Current timestamp or tick used as the baseline.
/// @throws std::bad_alloc when logging allocates.
void session::advance_loading(std::uint64_t now) {
    pump_offers();
    send_upload_chunks();
    request_downloads(false);
    report_catalog_state();

    const engine::core::const_byte_span thumbnail =
        std::as_bytes(std::span(impl_->context.thumbnail_hash));

    if (impl_->context.has_thumbnail_hash && !impl_->context.thumbnail_warned &&
        impl_->context.catalog_complete &&
        now - impl_->context.connect_started > thumbnail_grace_ms &&
        !impl_->context.resources->find_hash(thumbnail).has_value()) {
        impl_->context.thumbnail_warned = true;
        engine::core::log_warning(engine::i18n::key::logThumbnailMissing);
    }

    if (impl_->context.loading_step == loading_phase::Sync) {
        if (impl_->context.catalog_complete && impl_->context.uploads_done &&
            impl_->context.resources->missing_count() == 0) {
            impl_->context.loading_step = loading_phase::Load;
            impl_->context.load_task = 0;

            impl_->context.load_tasks =
                static_cast<std::uint32_t>(
                    impl_->context.room->players.size()) +
                1U;
        }

        return;
    }

    if (impl_->context.loading_step == loading_phase::Load) {
        finish_loading();
        return;
    }

    if (impl_->context.loading_step == loading_phase::VoiceClone &&
        !voice_prep_waiting()) {
        send_ready();
    }
}

void session::update() {
    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (impl_->context.last_ticks == 0) {
        impl_->context.last_ticks = now;
    }

    impl_->context.delta_time =
        static_cast<float>(now - impl_->context.last_ticks) / 1000.0F;

    impl_->context.delta_time = std::min(impl_->context.delta_time, 0.25F);
    impl_->context.last_ticks = now;

    poll_events();
    pump_library();
    pump_upload_request();

    if (impl_->context.host && impl_->context.server_state) {
        impl_->context.server_state->update();
    }

    if (impl_->context.current_stage == stage::Closed) {
        return;
    }

    if (impl_->context.loading_step == loading_phase::StartServer) {
        advance_boot();

        if (impl_->context.current_stage == stage::Closed) {
            return;
        }
    }

    if (!impl_->context.serve_only &&
        impl_->context.current_stage == stage::Connecting &&
        !impl_->context.welcome_received &&
        now - impl_->context.connect_started > connect_timeout_ms) {
        set_error(engine::i18n::key::netConnectServerFailed);
        return;
    }

    watch_voice_failure();

    if (impl_->context.current_stage == stage::Loading) {
        advance_loading(now);
    } else if (impl_->context.current_stage == stage::Playing) {
        pump_script_uploads();
        pump_offers();
        request_downloads(false);
        report_catalog_state();
        refresh_runtime();
        voice_prep_queue();
        send_upload_chunks();
        impl_->item_ops.pump_images();
        impl_->item_ops.confirm_pending();
    } else if (impl_->context.current_stage == stage::Preview) {
        try_send_join();
        try_send_claim();
        pump_offers();
        send_upload_chunks();
        refresh_role_previews();
        request_downloads(true);
    } else if (impl_->context.current_stage == stage::Serving) {
        serve_room();
        refresh_runtime();
        voice_prep_queue();
        send_upload_chunks();
    }

    if (impl_->context.chat_pending &&
        now - impl_->context.chat_sent_ticks > chat_timeout_ms) {
        impl_->context.chat_pending = false;
    }

    update_speed(now);
    play::room::update_sprite_targets(room());
    play::room::update_animations(room(), impl_->context.delta_time);
    advance_history_voice();
    update_progress();
}

void session::flush() const {
    if (impl_->context.server) {
        impl_->context.server->flush();
    }

    if (impl_->context.client) {
        impl_->context.client->flush();
    }
}

session::session(core::game &game_state, const session_config &config)
    : impl_(std::make_unique<impl>(*this)) {
    impl_->context.game = &game_state;
    impl_->context.host = config.host;
    impl_->context.serve_only = config.host && config.serve_only;
    impl_->context.map_index = config.map_index;
    impl_->context.connect_started = static_cast<std::uint64_t>(SDL_GetTicks());
    impl_->context.listen_port = config.port;
    impl_->context.join_host = config.join_host;
    impl_->context.join_port = config.join_port;
    impl_->context.voice_backend = config.voice_backend;
    impl_->context.host_roles = config.host_roles;
    impl_->context.bots_allowed = config.bots;
    impl_->context.bots_provider = config.bots_provider;
    impl_->context.bots_model = config.bots_model;
    impl_->context.bots_key = config.bots_key;
    impl_->context.admin_password = config.admin_password;
    impl_->context.last_reported_missing = 0xFFFFFFFFU;
    impl_->context.current_stage = stage::Connecting;
    impl_->context.last_ticks = impl_->context.connect_started;
    impl_->context.speed_ticks = impl_->context.connect_started;

    impl_->context.room->capacity = static_cast<std::uint32_t>(
        SDL_clamp(config.capacity, 1, static_cast<int>(max_players)));

    impl_->context.room->voice_synthesis = config.voice_synthesis;

    impl_->context.room->voice_translation =
        config.voice_synthesis && config.voice_translation;

    impl_->context.room->room_name = config.room_name;

    if (config.host && config.map_index < game_state.data()->maps().size()) {
        const auto &source_map = game_state.data()->maps().at(config.map_index);
        impl_->context.room->map_id = source_map.id;
        impl_->context.room->map_name = source_map.name;
    }

    impl_->context.hashes = std::make_unique<engine::core::task_pool>(2);

    impl_->context.resources = std::make_unique<resource_store>(
        game_state.data()->user_dir(), impl_->context.hashes.get());

    if (!impl_->context.serve_only) {
        impl_->context.library = std::make_unique<data::library_index>(
            game_state.data()->user_dir());

        impl_->context.library->start();
        impl_->context.client = std::make_unique<engine::network::host>();
    }

    if (config.host) {
        impl_->context.server = std::make_unique<engine::network::host>();
    }
}

session::~session() {
    stop_history_voice();

    if (impl_->context.server) {
        impl_->context.server->disconnect_all();
    }

    if (impl_->context.client) {
        impl_->context.client->disconnect_all();
    }

    if (impl_->context.voice) {
        impl_->context.voice->stop();
    }

    impl_->context.library.reset();
    impl_->context.hashes.reset();
    clear_script_uploads();

    {
        const std::scoped_lock lock(impl_->context.offer_mutex);
        impl_->context.offer_done.clear();
    }

    {
        const std::scoped_lock lock(impl_->context.boot_mutex);
        impl_->context.boot_done.clear();
    }

    impl_->context.offer_queue.clear();
    impl_->context.offer_running.clear();
    impl_->context.boot_hash_paths.clear();
    impl_->context.server_state.reset();

    for (session_player &player : impl_->context.room->players) {
        release_character(player);
    }

    impl_->context.room->map = play::map{};
}

session_context &session::context() { return impl_->context; }

const session_context &session::context() const { return impl_->context; }

bool session::uses_host_roles() const {
    const session_context &ctx = impl_->context;

    if (ctx.host_characters) {
        return true;
    }

    if (!ctx.host) {
        return false;
    }

    return ctx.host_roles ||
           (ctx.game != nullptr && ctx.game->lobby().state().host_roles);
}

play::room_view &session::room_view() { return impl_->room_view; }

const play::room_view &session::room_view() const { return impl_->room_view; }

play::room &session::room() { return impl_->room_view.data(); }

const play::room &session::room() const { return impl_->room_view.data(); }

session_boot &session::boot() { return impl_->boot; }

const session_boot &session::boot() const { return impl_->boot; }

session_resources &session::resources() { return impl_->resources; }

const session_resources &session::resources() const { return impl_->resources; }

session_voice &session::voice() { return impl_->voice; }

const session_voice &session::voice() const { return impl_->voice; }

session_bots &session::bots() { return impl_->bots; }

const session_bots &session::bots() const { return impl_->bots; }

session_scripts &session::scripts() { return impl_->scripts; }

const session_scripts &session::scripts() const { return impl_->scripts; }

session_loading &session::loading() { return impl_->loading; }

const session_loading &session::loading() const { return impl_->loading; }

session_messages &session::messages() { return impl_->messages; }

const session_messages &session::messages() const { return impl_->messages; }

session_commands &session::commands() { return impl_->commands; }

const session_commands &session::commands() const { return impl_->commands; }

session_room &session::room_ops() { return impl_->room_ops; }

const session_room &session::room_ops() const { return impl_->room_ops; }

session_net &session::net_ops() { return impl_->net_ops; }

const session_net &session::net_ops() const { return impl_->net_ops; }

session_downloads &session::downloads() { return impl_->downloads; }

const session_downloads &session::downloads() const { return impl_->downloads; }

session_load &session::load() { return impl_->load; }

const session_load &session::load() const { return impl_->load; }

class voice_prep &session::voice_prep() { return impl_->voice_prep; }

const class voice_prep &session::voice_prep() const {
    return impl_->voice_prep;
}

session_messages_room &session::message_room() { return impl_->message_room; }

const session_messages_room &session::message_room() const {
    return impl_->message_room;
}

session_messages_catalog &session::message_catalog() {
    return impl_->message_catalog;
}

const session_messages_catalog &session::message_catalog() const {
    return impl_->message_catalog;
}

session_messages_voice &session::message_voice() {
    return impl_->message_voice;
}

const session_messages_voice &session::message_voice() const {
    return impl_->message_voice;
}

session_items &session::item_ops() { return impl_->item_ops; }

const session_items &session::item_ops() const { return impl_->item_ops; }
} // namespace manotete::game::net
