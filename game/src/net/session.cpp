#include "mano/game/net/session.h"

#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/assets/cache.h"
#include "mano/game/assets/voice.h"
#include "mano/game/data/library_index.h"
#include "mano/game/net/resource_store.h"
#include "mano/game/net/server.h"
#include "mano/game/net/voice_prep.h"
#include "mano/game/play/presentation.h"
#include "mano/game/play/rules.h"
#include "mano/game/recording/recorder.h"

namespace mano::game::net {
namespace {

constexpr std::uint64_t chat_timeout_ms = 3000;
constexpr std::uint64_t connect_timeout_ms = 8000;

constexpr std::uint64_t download_timeout_ms = 5000;

/** A served room copies the whole catalog into its own resource store, and that
    copy scans every entry, so it waits for a change or this interval instead of
    running on every frame. */
constexpr std::uint64_t catalog_mirror_interval_ms = 100;

/** How long to wait after entering the room before reporting a thumbnail the
    catalog never carried. */
constexpr std::uint64_t thumbnail_grace_ms = 10000;

/** Expires a pending download that stopped making progress, whatever the
    stage: the request is reported to the log and sent again. The room keeps
    waiting for every resource; nothing is ever skipped. */
void expire_download(session &session_data, std::uint64_t now) {
    if (session_data.download_index < 0 ||
        now - session_data.download_progress_ticks <= download_timeout_ms) {
        return;
    }

    const resource_entry *entry = session_data.resources->at(
        static_cast<std::size_t>(session_data.download_index));

    if (entry != nullptr) {
        engine::core::log_warning(engine::i18n::key::logDownloadTimeout,
                                  entry->rel.c_str());
    }

    session_data.download_index = -1;
    session_data.download_progress_ticks = 0;
}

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

/** Tells the server this client counts as a member. The message waits for the
    Welcome that carries the player id, so it can be queued every frame until
    that arrives and is sent exactly once afterwards. */
void try_send_join(session &session_data) {
    if (!session_data.joined || session_data.join_sent ||
        session_data.self_id == 0) {
        return;
    }

    session_data.join_sent = true;

    const std::uint32_t empty = 0;
    client_send(session_data, msg::Join, &empty, sizeof(empty));
}

} // namespace

void set_error(session &session_data, std::string_view key) {
    engine::core::log_error(key);
    session_data.error = key;
    session_data.current_stage = stage::Closed;
}

const char *session::error_text() const {
    if (error.empty()) {
        return "";
    }

    return engine::i18n::tr(error).data();
}

void apply_global_music(session &session_data, std::uint32_t index) {
    if (session_data.global_music_index == index) {
        return;
    }

    session_data.global_music_index = index;

    if (session_data.game != nullptr &&
        session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_music(index);
    }
}

void apply_room_state(session &session_data, const message_room_state &state) {
    session_data.last_room_state = state;
    session_data.room_state_seen = true;
    apply_global_music(session_data, state.global_music_index);

    std::vector<session_player> removed = play::apply_room_state(
        session_data, state, session_data.current_stage == stage::Playing);

    for (session_player &player : removed) {
        release_character(session_data, player);
    }

    session_data.voice_backend.tts_online = state.voice_online != 0;
    session_data.voice_backend.mt_online = state.mt_online != 0;
}

void serve_room(session &session_data) {
    server_state *state = session_data.server_state.get();

    if (state == nullptr) {
        return;
    }

    open_room(*state);

    message_room_state room{};
    wire_copy(room.room_name, sizeof(room.room_name), session_data.room_name);
    wire_copy(room.map_id, sizeof(room.map_id), session_data.map_id);
    wire_copy(room.map_name, sizeof(room.map_name), session_data.map_name);

    room.capacity = session_data.capacity;
    room.global_music_index = session_data.global_music_index;
    room.voice_synthesis = session_data.voice_synthesis ? 1 : 0;
    room.voice_translation = session_data.voice_translation ? 1 : 0;

    room.voice_online =
        session_data.voice_synthesis && session_data.voice_backend.tts_online
            ? 1
            : 0;

    room.mt_online =
        session_data.voice_translation && session_data.voice_backend.mt_online
            ? 1
            : 0;

    for (const server_peer &peer : state->peers) {
        if (!holds_slot(peer) || !peer.joined || room.count >= max_players) {
            continue;
        }

        room.players[room.count++] = peer.info;
    }

    roles_fill_room(*state, room);
    apply_room_state(session_data, room);

    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (state->catalog.size() == session_data.mirror_entries &&
        now - session_data.mirror_ticks < catalog_mirror_interval_ms) {
        return;
    }

    session_data.mirror_entries = state->catalog.size();
    session_data.mirror_ticks = now;

    for (const server_catalog_entry &entry : state->catalog) {
        const int index = session_data.resources->add(
            entry.hash.data(), entry.size, entry.owner, entry.kind, entry.rel);

        if (index < 0) {
            continue;
        }

        const server_resource *resource =
            state->resource_find(entry.hash.data());

        if (resource != nullptr && resource->available) {
            session_data.resources->set_path(index, resource->path);
        }
    }
}

void restore_history(session &session_data, const message_history_line *lines,
                     std::size_t count) {
    play::restore_history(session_data, lines, count);
}

void handle_chat(session &session_data, const message_chat &chat) {
    play::handle_chat(session_data, chat.speaker,
                      wire_text(chat.text, chat_capacity));
}

void handle_chat_rejected(session &session_data,
                          const message_chat_rejected &) {
    session_data.chat_pending = false;

    session_data.moderation_notice =
        engine::i18n::tr(engine::i18n::key::playModerationRejected);

    session_data.moderation_notice_ticks =
        static_cast<std::uint64_t>(SDL_GetTicks());
}

void session::update() {
    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (last_ticks == 0) {
        last_ticks = now;
    }

    delta_time = static_cast<float>(now - last_ticks) / 1000.0f;

    if (delta_time > 0.25f) {
        delta_time = 0.25f;
    }

    last_ticks = now;

    if (server) {
        server->poll([this](engine::network::event_kind kind,
                            std::uint32_t peer, std::uint32_t type,
                            const void *data, std::size_t size) {
            handle_net_event(*this, true, kind, peer, type, data, size);
        });
    }

    if (client) {
        client->poll([this](engine::network::event_kind kind,
                            std::uint32_t peer, std::uint32_t type,
                            const void *data, std::size_t size) {
            handle_net_event(*this, false, kind, peer, type, data, size);
        });
    }

    if (library) {
        library->pump();

        if (!library_resolved && library->ready()) {
            library_resolved = true;
            resolved_entries = resources->entries.size();
            resolve_library_entries(*this);
        }
    }

    resources->pump();

    if (library_resolved && resolved_entries != resources->entries.size()) {
        resolved_entries = resources->entries.size();
        resolve_library_entries(*this);
    }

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

    if (host && voice_synthesis && voice &&
        voice->state() == assets::voice_state::Failed) {
        voice_synthesis = false;
        voice_translation = false;

        if (server_state) {
            refresh_room(*server_state);
        }
    }

    if (current_stage == stage::Loading) {
        expire_download(*this, now);
        pump_offers(*this);
        send_upload_chunks(*this);
        request_download(*this);
        report_catalog_state(*this);

        if (has_thumbnail_hash && !thumbnail_warned && catalog_complete &&
            now - connect_started > thumbnail_grace_ms &&
            resources->find_hash(thumbnail_hash.data()) < 0) {
            thumbnail_warned = true;

            engine::core::log_warning(engine::i18n::key::logThumbnailMissing);
        }

        if (loading_step == loading_phase::Sync && catalog_complete &&
            uploads_done && resources->missing_count() == 0) {
            loading_step = loading_phase::Load;
            load_task = 0;
            load_tasks = static_cast<std::uint32_t>(players.size()) + 1u;
        } else if (loading_step == loading_phase::Load) {
            if (load_task < load_tasks) {
                run_load_task(*this);
            } else if (!ready_sent && (game->assets == nullptr ||
                                       game->assets->pending() == 0)) {
                voice_prep_queue(*this);

                if (voice_prep_waiting(*this)) {
                    loading_step = loading_phase::Voiceprint;
                } else {
                    send_ready(*this);
                }
            }
        } else if (loading_step == loading_phase::Voiceprint) {
            if (!voice_prep_waiting(*this)) {
                send_ready(*this);
            }
        }
    } else if (current_stage == stage::Playing) {
        expire_download(*this, now);
        request_download(*this);
        report_catalog_state(*this);
        refresh_runtime(*this);
        voice_prep_queue(*this);
    } else if (current_stage == stage::Preview) {
        try_send_join(*this);
        try_send_claim(*this);
        pump_offers(*this);
        send_upload_chunks(*this);

        expire_download(*this, now);

        refresh_role_previews(*this);
        request_download_ex(*this, true);
    } else if (current_stage == stage::Serving) {
        serve_room(*this);
        refresh_runtime(*this);
        voice_prep_queue(*this);
    }

    if (chat_pending && now - chat_sent_ticks > chat_timeout_ms) {
        chat_pending = false;
    }

    update_speed(*this, now);
    play::update_sprite_targets(*this);
    play::update_animations(*this, delta_time);
    update_progress(*this);
}

void session::flush() {
    if (server) {
        server->flush();
    }

    if (client) {
        client->flush();
    }
}

session::session(core::state &game_state, const session_config &config)
    : game(&game_state), host(config.host), map_index(config.map_index) {
    capacity = static_cast<std::uint32_t>(
        SDL_clamp(config.capacity, 1, static_cast<int>(max_players)));

    voice_synthesis = config.voice_synthesis;
    voice_translation = config.voice_synthesis && config.voice_translation;
    voice_backend = config.voice_backend;
    room_name = config.room_name;
    admin_password = config.admin_password;
    host_roles = config.host_roles;
    serve_only = host && config.serve_only;
    listen_port = config.port;
    join_host = config.join_host;
    join_port = config.join_port;
    current_stage = stage::Connecting;
    loading_step = loading_phase::StartServer;
    boot = boot_step::BindServer;
    connect_started = static_cast<std::uint64_t>(SDL_GetTicks());
    last_ticks = connect_started;
    last_reported_missing = 0xFFFFFFFFu;
    speed_ticks = connect_started;

    if (host && map_index < game_state.data->maps().size()) {
        const auto &source_map = game_state.data->maps()[map_index];
        map_id = source_map.id;
        map_name = source_map.name;
    }

    hashes = std::make_unique<engine::core::task_pool>(2);

    resources = std::make_unique<resource_store>(game_state.data->user_dir(),
                                                 hashes.get());

    /** A room only matches its catalog against this machine's library, so a
        headless server skips the scan and its worker. */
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

    {
        const std::lock_guard<std::mutex> lock(offer_mutex);
        offer_done.clear();
    }

    {
        const std::lock_guard<std::mutex> lock(boot_mutex);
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

std::uint32_t self_resource_owner(const session &session_data) {
    const session_player *self = session_data.self();

    if (self != nullptr && self->info.resource_owner != 0) {
        return self->info.resource_owner;
    }

    return session_data.self_id;
}

void refresh_role_previews(session &session_data) {
    for (playable_role &role : session_data.role_catalog) {
        if (!role.has_preview_hash || !role.preview.empty()) {
            continue;
        }

        const int index =
            session_data.resources->find_hash(role.preview_hash.data());

        if (index < 0) {
            continue;
        }

        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(index));

        if (entry != nullptr && entry->available) {
            role.preview = entry->path;
        }
    }
}

std::uint32_t session::cooldown_remaining(std::uint64_t now_ms) const {
    return play::room::cooldown_remaining(now_ms);
}

bool session::can_speak() const {
    if (current_stage != stage::Playing || chat_pending || observer) {
        return false;
    }

    const session_player *self = session::self();

    if (self == nullptr || !self->info.in_game) {
        return false;
    }

    return cooldown_remaining(static_cast<std::uint64_t>(SDL_GetTicks())) == 0;
}

void session::send_chat(const std::string &text) {
    if (text.empty() || !can_speak()) {
        return;
    }

    message_chat chat;
    std::memset(&chat, 0, sizeof(chat));
    wire_copy(chat.text, sizeof(chat.text), text);
    client_send(*this, msg::Chat, &chat, sizeof(chat));
    chat_pending = true;
    chat_sent_ticks = static_cast<std::uint64_t>(SDL_GetTicks());
}

void session::send_move(int scene_data) {
    message_move move;
    move.scene = scene_data;
    client_send(*this, msg::Move, &move, sizeof(move));
}

void session::send_teleport(std::uint32_t target) {
    message_teleport teleport;
    teleport.target = target;
    client_send(*this, msg::Teleport, &teleport, sizeof(teleport));
}

void session::send_stand(std::uint32_t target) {
    message_stand stand;
    stand.target = target;
    client_send(*this, msg::Stand, &stand, sizeof(stand));
}

void session::send_expression(std::uint32_t index) {
    message_expression expression_data;
    expression_data.index = index;

    client_send(*this, msg::Expression, &expression_data,
                sizeof(expression_data));
}

void session::send_admin_login(const std::string &password) {
    message_admin_login login;
    std::memset(&login, 0, sizeof(login));
    wire_copy(login.password, sizeof(login.password), password);
    client_send(*this, msg::AdminLogin, &login, sizeof(login));
}

void session::send_kick(std::uint32_t target) {
    message_kick kick;
    kick.target = target;
    client_send(*this, msg::Kick, &kick, sizeof(kick));
}

bool session::observer_mode() const { return observer; }

void session::submit_chat(std::string_view text) {
    send_chat(std::string(text));
}

void session::submit_move(int scene_data) { send_move(scene_data); }

void session::submit_stand(std::uint32_t target) { send_stand(target); }

void session::submit_expression(std::uint32_t index) { send_expression(index); }

void session::submit_teleport(std::uint32_t target) { send_teleport(target); }

bool session::admin_available() const { return true; }

void session::submit_admin_login(std::string_view password) {
    send_admin_login(std::string(password));
}

void session::submit_kick(std::uint32_t target) { send_kick(target); }

} // namespace mano::game::net
