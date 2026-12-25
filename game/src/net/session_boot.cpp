#include "manotete/game/net/session_boot.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/voice_prep.h"

namespace manotete::game::net {
struct session_boot::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_boot::session_boot(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_boot::~session_boot() = default;

namespace {
constexpr float boot_progress_bind = 0.02F;
constexpr float boot_progress_hash_from = 0.03F;
constexpr float boot_progress_hash_span = 0.07F;
constexpr float boot_progress_connect = 0.12F;
constexpr float boot_progress_wait = 0.15F;

/// The band the local translation model loading crawls through; the loader
/// reports no numeric progress, so the bar advances on an estimate while the
/// detail text names the model that is loading.
constexpr float boot_progress_mt_from = 0.30F;

constexpr float boot_progress_mt_span = 0.08F;

/// The band the host clones its own role voices through. It must stay at or
/// below `boot_progress_done`, because the bar never moves backwards once the
/// sync phase takes over.
constexpr float boot_progress_clone_from = 0.38F;

constexpr float boot_progress_clone_span = 0.02F;

constexpr float boot_progress_crawl_cap = 0.95F;

constexpr std::uint64_t boot_mt_estimate_ms = 60000;

constexpr float boot_progress_done = 0.40F;

/// Collects, on the main thread, the files whose digests the server needs.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
} // namespace

[[nodiscard]] std::vector<std::string>
session_boot::snapshot_boot_paths() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<std::string> paths;
    core::game &game = *ctx.game;

    if (ctx.map_index < game.data()->maps().size()) {
        const data::map &map_data = game.data()->maps().at(ctx.map_index);

        if (!map_data.thumbnail.empty()) {
            paths.push_back(game.data()->path(map_data.thumbnail));
        }
    }

    if (!ctx.host_roles && !game.lobby().state().host_roles) {
        return paths;
    }

    for (const core::host_role &prepared :
         game.lobby().state().prepared_roles) {
        const data::character *source =
            library_character(game, prepared.character_id);

        if (source == nullptr) {
            continue;
        }

        const std::string path = character_preview(game, *source);

        if (!path.empty()) {
            paths.push_back(path);
        }
    }

    return paths;
}

void session_boot::submit_boot_hash(std::string_view path) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    auto slot = std::make_shared<boot_hash_slot>();
    slot->path.assign(path);
    session_context *owner = &ctx;

    const bool submitted = ctx.hashes->submit({
        .work =
            [owner, slot] {
                try {
                    slot->ok =
                        engine::platform::file::file_io::exists(slot->path);

                    if (slot->ok) {
                        slot->digest =
                            engine::core::sha256::sha256_file(slot->path);
                    }
                } catch (const std::exception &) {
                    slot->ok = false;
                }

                const std::scoped_lock lock(owner->boot_mutex);

                owner->boot_done.push_back(slot);
            },
        .discard = {},
    });

    if (submitted) {
        ++ctx.boot_hash_total;
        ctx.boot_hash_paths.emplace_back(path);
    }
}

void session_boot::queue_boot_hashes() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (const std::string &path : session_.snapshot_boot_paths()) {
        const bool seen = std::ranges::find(ctx.boot_hash_paths, path) !=
                          ctx.boot_hash_paths.end();

        if (!seen) {
            session_.submit_boot_hash(path);
        }
    }
}

void session_boot::start_voice() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.room->voice_synthesis) {
        return;
    }

    ctx.voice_started = SDL_GetTicks();

    try {
        ctx.voice = std::make_unique<assets::voice>();
        ctx.voice->start(ctx.room->voice_translation, ctx.voice_backend);
    } catch (const std::exception &) {
        ctx.voice.reset();
        ctx.room->voice_synthesis = false;
        ctx.room->voice_translation = false;
    }
}

/// Catalogues one file this machine serves straight from its data directory.
/// A room without a client has nothing else to offer its players, so the host
/// serves them itself; the file stays owned so this machine keeps reading that
/// original instead of a cached copy of it.
/// @param kind Category discriminator selecting the handled case.
/// @param rel Relative path inside the package tree.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
[[nodiscard]] bool session_boot::publish_room_file(resource_kind kind,
                                                   std::string_view rel) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.server_state->publish_local_file(session_, kind, rel, true);
}

/// Publishes one prepared role's character document, then the art and voices
/// it points at; nothing travels when the document itself is unservable.
/// @param character_data Mutable character entity updated from the parsed data.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void session_boot::publish_character_files(
    const data::character &character_data) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (const manifest_file &file : character_manifest(character_data)) {
        if (!session_.publish_room_file(file.kind, file.rel) &&
            file.kind == resource_kind::CharacterJson) {
            return;
        }
    }
}

/// Publishes the files behind every prepared role, matched by id against the
/// local character table.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void session_boot::publish_prepared_roles() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!(ctx.host_roles || ctx.game->lobby().state().host_roles)) {
        return;
    }

    for (const core::host_role &prepared :
         ctx.game->lobby().state().prepared_roles) {
        for (const data::character &character_data :
             ctx.game->data()->characters()) {
            if (character_data.id != prepared.character_id) {
                continue;
            }

            session_.publish_character_files(character_data);

            break;
        }
    }
}

/// Publishes the map the room plays and, when the room supplies the role list,
/// the characters it can be played with.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void session_boot::publish_local_room() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const data::map *map_data = ctx.server_state->server_map();

    if (map_data == nullptr) {
        return;
    }

    for (const manifest_file &file : room_manifest(*map_data)) {
        if (!session_.publish_room_file(file.kind, file.rel) &&
            file.kind == resource_kind::MapJson) {
            session_.set_error(engine::i18n::key::cliMapUnreadable);
            return;
        }
    }

    session_.publish_prepared_roles();
}

void session_boot::bind_server() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.host) {
        if (!ctx.client->connect(ctx.join_host, ctx.join_port)) {
            session_.set_error(engine::i18n::key::netConnectServerFailed);
            return;
        }

        ctx.boot = boot_step::WaitReady;
        return;
    }

    // The capacity applies to players who entered the room, so the connections
    // of everyone still on the join screen are kept on top of it.
    const std::size_t max_clients =
        static_cast<std::size_t>(ctx.room->capacity) + lobby_viewer_slots;

    if (!ctx.server->listen(
            {.port = ctx.listen_port, .max_clients = max_clients})) {
        session_.set_error(engine::i18n::key::errPortInvalid);
        return;
    }

    ctx.server_started = true;

    engine::core::log_info(engine::i18n::key::logServerStarted,
                           static_cast<unsigned long long>(ctx.listen_port));

    session_.start_voice();
    session_.queue_boot_hashes();
    ctx.boot = boot_step::PrepareRoles;
}

void session_boot::prepare_roles() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    while (ctx.hashes->poll()) {
    }

    std::shared_ptr<boot_hash_slot> slot;

    for (;;) {
        {
            const std::scoped_lock lock(ctx.boot_mutex);

            if (ctx.boot_done.empty()) {
                break;
            }

            slot = std::move(ctx.boot_done.front());
            ctx.boot_done.pop_front();
        }

        if (slot->ok) {
            ctx.digests.by_path[slot->path] = slot->digest;
        }

        ++ctx.boot_hash_done;
    }

    if (ctx.boot_hash_done < ctx.boot_hash_total) {
        return;
    }

    ctx.server_state = server_ops::create(session_, ctx.digests);

    if (!ctx.server_state) {
        session_.set_error(engine::i18n::key::netConnectServerFailed);
        return;
    }

    if (ctx.serve_only) {
        session_.publish_local_room();

        if (ctx.current_stage == stage::Closed) {
            return;
        }
    }

    ctx.boot = boot_step::Connect;
}

void session_boot::connect_local() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.serve_only) {
        ctx.boot = boot_step::Done;
        ctx.current_stage = stage::Serving;
        return;
    }

    if (!ctx.client->connect("127.0.0.1", ctx.listen_port)) {
        session_.set_error(engine::i18n::key::netConnectServerFailed);
        return;
    }

    ctx.client_connected = true;
    ctx.boot = boot_step::WaitReady;
}

void session_boot::wait_ready() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.welcome_received) {
        return;
    }

    if (ctx.voice && ctx.voice->state() == assets::voice_state::Loading) {
        return;
    }

    if (ctx.host && ctx.host_roles && ctx.room->voice_synthesis && ctx.voice) {
        ctx.boot = boot_step::VoiceClone;
        return;
    }

    ctx.boot = boot_step::Done;
    ctx.current_stage = stage::Preview;
}

void session_boot::clone_host_voices() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    session_.voice_prep_queue_roles();

    const voice_prep_state progress = session_.voice_prep_progress();

    if (progress.done < progress.total) {
        return;
    }

    ctx.boot = boot_step::Done;
    ctx.current_stage = stage::Preview;
}

void session_boot::advance_boot() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.current_stage != stage::Connecting) {
        return;
    }

    switch (ctx.boot) {
    case boot_step::BindServer:
        session_.bind_server();
        break;

    case boot_step::PrepareRoles:
        session_.prepare_roles();
        break;

    case boot_step::Connect:
        session_.connect_local();
        break;

    case boot_step::WaitReady:
        session_.wait_ready();
        break;

    case boot_step::VoiceClone:
        session_.clone_host_voices();
        break;

    case boot_step::Done:
        break;
    }
}

[[nodiscard]] float session_boot::boot_progress() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (ctx.boot) {
    case boot_step::BindServer:
        return boot_progress_bind;

    case boot_step::PrepareRoles: {
        if (ctx.boot_hash_total == 0) {
            return boot_progress_hash_from + boot_progress_hash_span;
        }

        const float fraction = static_cast<float>(ctx.boot_hash_done) /
                               static_cast<float>(ctx.boot_hash_total);

        return boot_progress_hash_from +
               (boot_progress_hash_span * SDL_min(1.0F, fraction));
    }

    case boot_step::Connect:
        return boot_progress_connect;

    case boot_step::WaitReady: {
        if (ctx.voice != nullptr && ctx.voice_started != 0 &&
            ctx.voice->state() == assets::voice_state::Loading) {
            const auto elapsed =
                static_cast<double>(SDL_GetTicks() - ctx.voice_started);

            const double crawl =
                SDL_min(static_cast<double>(boot_progress_crawl_cap),
                        elapsed / static_cast<double>(boot_mt_estimate_ms));

            return boot_progress_mt_from +
                   (boot_progress_mt_span * static_cast<float>(crawl));
        }

        return boot_progress_wait;
    }

    case boot_step::VoiceClone: {
        const voice_prep_state progress = session_.voice_prep_progress();

        if (progress.total == 0) {
            return boot_progress_clone_from + boot_progress_clone_span;
        }

        const float fraction = static_cast<float>(progress.done) /
                               static_cast<float>(progress.total);

        return boot_progress_clone_from +
               (boot_progress_clone_span * SDL_min(1.0F, fraction));
    }

    case boot_step::Done:
        return boot_progress_done;
    }

    return boot_progress_bind;
}

[[nodiscard]] std::string_view session_boot::boot_detail_key() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.host && ctx.voice &&
        ctx.voice->state() == assets::voice_state::Loading) {
        return engine::i18n::key::netLoadingTranslateModel;
    }

    switch (ctx.boot) {
    case boot_step::BindServer:
        return engine::i18n::key::netBindingPort;

    case boot_step::PrepareRoles:
        return engine::i18n::key::netPreparingRoom;

    case boot_step::Connect:
    case boot_step::WaitReady:
    case boot_step::VoiceClone:
    case boot_step::Done:
        break;
    }

    return engine::i18n::key::netWaitingServer;
}
} // namespace manotete::game::net
