#include "manotete/game/net/session_messages_room.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
struct session_messages_room::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_messages_room::session_messages_room(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_messages_room::~session_messages_room() = default;

namespace {} // namespace

[[nodiscard]] std::string
session_messages_room::script_asset_path(std::string_view rel) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (rel.empty()) {
        return {};
    }

    if (const resource_entry *entry = ctx.resources->find_rel(0, rel);
        entry != nullptr && entry->available) {
        return entry->path;
    }

    return {};
}

[[nodiscard]] play::script_line session_messages_room::staged_script_line(
    const message_script_line &message) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    play::script_line line;

    line.background = session_.script_asset_path(wire_text(message.background));

    line.name = std::string(wire_text(message.name));

    line.color = {
        message.color.at(0),
        message.color.at(1),
        message.color.at(2),
    };

    line.text = std::string(wire_text(message.text));
    line.line = message.line;
    line.total_lines = message.total_lines;
    line.utterance = message.utterance;
    line.voiced = message.voiced != 0;
    line.preset_voiced = message.preset_voiced != 0;
    line.echo = message.echo != 0;

    const std::uint32_t actors = std::min<std::uint32_t>(
        message.actor_count, static_cast<std::uint32_t>(max_script_actors));

    line.actors.reserve(actors);

    std::ranges::transform(
        std::views::counted(message.actors.begin(),
                            static_cast<std::ptrdiff_t>(actors)),
        std::back_inserter(line.actors),
        [&session_](const message_script_actor &source) {
            play::script_actor actor;

            actor.sprite = session_.script_asset_path(wire_text(source.sprite));

            actor.position = source.position;
            actor.humanoid = source.humanoid != 0;

            return actor;
        });

    return line;
}

void session_messages_room::apply_roles(const message_roles &payload) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.role_catalog.clear();

    const std::vector<data::character> &characters =
        ctx.game->data()->characters();

    const std::size_t count =
        SDL_min(static_cast<std::size_t>(payload.count), max_roles);

    for (std::size_t index = 0; index < count; ++index) {
        const message_role_entry &entry = payload.roles.at(index);

        playable_role role;
        role.id = std::string(wire_text(entry.character_id));
        role.name = std::string(wire_text(entry.character_name));

        role.color = {entry.color.at(0), entry.color.at(1), entry.color.at(2)};

        role.unique = entry.unique != 0;
        role.taken = entry.taken != 0;

        if (entry.has_preview != 0) {
            std::memcpy(role.preview_hash.data(), entry.preview.data(),
                        hash_size);

            role.has_preview_hash = true;
        }

        if (ctx.host) {
            for (std::size_t local = 0; local < characters.size(); ++local) {
                if (characters.at(local).id != role.id) {
                    continue;
                }

                role.has_local = true;
                role.local_index = local;

                if (!characters.at(local).expressions.empty()) {
                    role.preview = ctx.game->absolute_path(
                        characters.at(local).expressions.front().sprite);
                }

                break;
            }
        }

        ctx.role_catalog.push_back(std::move(role));
    }

    session_.refresh_role_previews();
}

void session_messages_room::apply_welcome(const message_welcome &welcome) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.room->self_id = welcome.player_id;

    ctx.room->room_name = std::string(wire_text(welcome.room_name));

    ctx.room->map_id = std::string(wire_text(welcome.map_id));

    ctx.room->map_name = std::string(wire_text(welcome.map_name));

    ctx.room->capacity = welcome.capacity;
    ctx.room->voice_synthesis = welcome.voice_synthesis != 0;
    ctx.room->voice_translation = welcome.voice_translation != 0;
    ctx.voice_backend.tts_online = welcome.voice_online != 0;
    ctx.voice_backend.mt_online = welcome.mt_online != 0;
    ctx.host_characters = welcome.host_characters != 0;
    ctx.bots_enabled = welcome.bots_enabled != 0;
    ctx.welcome_received = true;
    ctx.has_thumbnail_hash = welcome.has_thumbnail != 0;

    if (ctx.has_thumbnail_hash) {
        std::memcpy(ctx.thumbnail_hash.data(), welcome.thumbnail.data(),
                    hash_size);
    }

    if (ctx.host) {
        session_.queue_manifest();
    }

    session_.try_send_claim();
}

void session_messages_room::apply_reject(const message_reject &reject) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.set_error(wire_text(reject.reason));
}

void session_messages_room::apply_room_closed(
    const message_room_closed &closed) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.joined = false;
    session_.set_error(wire_text(closed.reason));
}

void session_messages_room::apply_room_state_message(
    const message_room_state &room) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    session_.apply_room_state(room);

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_room(room);
    }
}

void session_messages_room::apply_room_state_packet(const void *data,
                                                    std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_room_state room{};

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!protocol_wire::decode_room_state(bytes, room)) {
        return;
    }

    session_.apply_room_state_message(room);
}

void session_messages_room::apply_roles_message(const message_roles &roles) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.apply_roles(roles);
}

void session_messages_room::apply_role_denied(
    [[maybe_unused]] const message_role_denied &denied) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    engine::core::log_warning(
        engine::i18n::key::logRoleRefused,
        static_cast<unsigned long long>(ctx.room->self_id));

    ctx.claim = {};
    ctx.claim_requested = false;
    ctx.claim_sent = false;
    ctx.current_stage = stage::Preview;
}

void session_messages_room::apply_role_history(const message_history &header,
                                               const std::uint8_t *body,
                                               std::size_t body_size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::size_t count =
        std::min<std::size_t>(header.count, history_restore_limit);

    if (body_size < count * sizeof(message_history_line)) {
        return;
    }

    session_.restore_history(std::bit_cast<const message_history_line *>(
                                 std::bit_cast<std::uintptr_t>(body)),
                             count);
}

void session_messages_room::apply_enter_accepted(
    const message_enter_accepted &accepted) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.enter_accepted = true;
    ctx.spawn_scene = accepted.scene;
    ctx.current_stage = stage::Playing;
    ctx.room->shown = {};
    ctx.room->dialog_active = false;
    ctx.room->dialog_voice = false;
    ctx.room->dialog_bot = false;
    ctx.wait_reason = accept_wait::None;
    ctx.wait_player = 0;
    ctx.wait_missing = 0;
    ctx.wait_status_received = false;

    session_.request_item_list();

    engine::core::log_info(
        engine::i18n::key::logLoadingFinished,
        static_cast<unsigned long long>(ctx.room->players.size()));
}

void session_messages_room::apply_wait_status(
    const message_wait_status &status) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (status.reason > static_cast<std::uint32_t>(accept_wait::VoicePrint)) {
        return;
    }

    ctx.wait_reason = static_cast<accept_wait>(status.reason);
    ctx.wait_player = status.player;
    ctx.wait_missing = status.missing;
    ctx.wait_status_received = true;
}

void session_messages_room::apply_admin_result(
    const message_admin_result &result) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    ctx.room->admin_logged = result.ok != 0;
}

void session_messages_room::apply_kicked([[maybe_unused]] const void *data,
                                         [[maybe_unused]] std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.set_error(engine::i18n::key::netKicked);
}

void session_messages_room::apply_ping(const message_ping &ping) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.client_send(msg::Pong, &ping, sizeof(ping));
}

void session_messages_room::apply_script_state_message(
    const message_script_state &status) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (status.active == 0) {
        play::room::apply_script_state(session_.room(), false,
                                       std::string_view{}, 0);
    } else {
        play::room::apply_script_state(
            session_.room(), true, wire_text(status.name), status.total_lines);
    }

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_script_state(status);
    }
}

void session_messages_room::apply_script_line_message(
    const message_script_line &line) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const play::script_line staged = session_.staged_script_line(line);

    play::room::apply_script_line(session_.room(), staged);

    if (ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_script_line(line, staged);
    }
}

void session_messages_room::apply_global_music_message(
    const message_global_music &music) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.apply_global_music(music.index);
}

void session_messages_room::apply_chat_rejected_message(
    const message_chat_rejected &rejected) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.handle_chat_rejected(rejected);
}

void session_messages_room::apply_cooldown(const message_cooldown &cooldown) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (cooldown.scene >= 0 && std::cmp_less(cooldown.scene, max_scenes)) {
        const std::uint64_t remaining =
            SDL_min(cooldown.remaining_ms, server_chat_cooldown_ms);

        ctx.room->cooldown_until.at(static_cast<std::size_t>(cooldown.scene)) =
            static_cast<std::uint64_t>(SDL_GetTicks()) + remaining;
    }

    ctx.chat_pending = false;
}

void session_messages_room::apply_cooldown_batch(const void *data,
                                                 std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<message_cooldown> batch;

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!protocol_wire::decode_cooldown_batch(bytes, batch)) {
        return;
    }

    for (const message_cooldown &cooldown : batch) {
        session_.apply_cooldown(cooldown);
    }
}

void session_messages_room::apply_bot_list(const message_bot_list &list) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.handle_bot_list(list);
}

void session_messages_room::apply_bot_state(const message_bot_state &bot) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.handle_bot_state(bot);
}

void session_messages_room::apply_bot_entry(const message_bot_entry &entry) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.handle_bot_entry(entry);
}

void session_messages_room::apply_bot_result(const message_bot_result &result) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.handle_bot_result(result);
}

void session_messages_room::dispatch_room_entry(msg type, const void *data,
                                                std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (type) {
    case msg::Welcome:
        if (size >= sizeof(message_welcome)) {
            session_.apply_welcome(*static_cast<const message_welcome *>(data));
        }

        break;
    case msg::Reject:
        if (size >= sizeof(message_reject)) {
            session_.apply_reject(*static_cast<const message_reject *>(data));
        }

        break;
    case msg::RoomState:
        session_.apply_room_state_packet(data, size);
        break;
    case msg::Roles:
        if (size >= sizeof(message_roles)) {
            session_.apply_roles_message(
                *static_cast<const message_roles *>(data));
        }

        break;
    case msg::RoleDenied:
        if (size >= sizeof(message_role_denied)) {
            session_.apply_role_denied(
                *static_cast<const message_role_denied *>(data));
        }

        break;
    case msg::RoleHistory:
        if (size >= sizeof(message_history)) {
            const std::span<const std::uint8_t> packet(
                static_cast<const std::uint8_t *>(data), size);

            const std::span<const std::uint8_t> body =
                packet.subspan(sizeof(message_history));

            session_.apply_role_history(
                *static_cast<const message_history *>(data), body.data(),
                body.size());
        }

        break;
    case msg::EnterAccepted:
        if (size >= sizeof(message_enter_accepted)) {
            session_.apply_enter_accepted(
                *static_cast<const message_enter_accepted *>(data));
        }

        break;
    case msg::WaitStatus:
        if (size >= sizeof(message_wait_status)) {
            session_.apply_wait_status(
                *static_cast<const message_wait_status *>(data));
        }

        break;
    case msg::AdminResult:
        if (size >= sizeof(message_admin_result)) {
            session_.apply_admin_result(
                *static_cast<const message_admin_result *>(data));
        }

        break;
    default:
        break;
    }
}

void session_messages_room::dispatch_room_script(msg type, const void *data,
                                                 std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (type) {
    case msg::Kicked:
        session_.apply_kicked(data, size);
        break;
    case msg::Ping:
        if (size >= sizeof(message_ping)) {
            session_.apply_ping(*static_cast<const message_ping *>(data));
        }

        break;
    case msg::ScriptState:
        if (size >= sizeof(message_script_state)) {
            session_.apply_script_state_message(
                *static_cast<const message_script_state *>(data));
        }

        break;
    case msg::ScriptLine:
        if (size >= sizeof(message_script_line)) {
            session_.apply_script_line_message(
                *static_cast<const message_script_line *>(data));
        }

        break;
    case msg::ScriptList:
        if (size >= sizeof(message_script_list)) {
            session_.apply_room_script_list(
                *static_cast<const message_script_list *>(data));
        }

        break;
    case msg::ScriptResult:
        if (size >= sizeof(message_script_result)) {
            session_.apply_room_script_result(
                *static_cast<const message_script_result *>(data));
        }

        break;
    case msg::GlobalMusic:
        if (size >= sizeof(message_global_music)) {
            session_.apply_global_music_message(
                *static_cast<const message_global_music *>(data));
        }

        break;
    case msg::Cooldown:
        session_.apply_cooldown_batch(data, size);
        break;
    default:
        break;
    }
}

void session_messages_room::dispatch_room_bots(msg type, const void *data,
                                               std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    switch (type) {
    case msg::ChatRejected:
        if (size >= sizeof(message_chat_rejected)) {
            session_.apply_chat_rejected_message(
                *static_cast<const message_chat_rejected *>(data));
        }

        break;
    case msg::BotList:
        if (size >= sizeof(message_bot_list)) {
            session_.apply_bot_list(
                *static_cast<const message_bot_list *>(data));
        }

        break;
    case msg::BotState:
        if (size >= sizeof(message_bot_state)) {
            session_.apply_bot_state(
                *static_cast<const message_bot_state *>(data));
        }

        break;
    case msg::BotEntry:
        if (size >= sizeof(message_bot_entry)) {
            session_.apply_bot_entry(
                *static_cast<const message_bot_entry *>(data));
        }

        break;
    case msg::BotResult:
        if (size >= sizeof(message_bot_result)) {
            session_.apply_bot_result(
                *static_cast<const message_bot_result *>(data));
        }

        break;
    case msg::RoomClosed:
        if (size >= sizeof(message_room_closed)) {
            session_.apply_room_closed(
                *static_cast<const message_room_closed *>(data));
        }

        break;
    default:
        break;
    }
}

void session_messages_room::dispatch_room_items(msg type, const void *data,
                                                std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;

    switch (type) {
    case msg::ItemList:
    case msg::ItemPending:
        session_.apply_item_list(data, size);
        break;
    case msg::ItemDelete:
        if (size >= sizeof(message_item_delete)) {
            session_.apply_item_delete(
                *static_cast<const message_item_delete *>(data));
        }

        break;
    case msg::ItemResult:
        if (size >= sizeof(message_item_result)) {
            session_.apply_item_result(
                *static_cast<const message_item_result *>(data));
        }

        break;
    case msg::ItemEvent:
        if (size >= sizeof(message_item_event)) {
            session_.apply_item_event(
                *static_cast<const message_item_event *>(data));
        }

        break;
    default:
        break;
    }
}

void session_messages_room::handle_room_message(std::uint32_t type,
                                                const void *data,
                                                std::size_t size) {
    [[maybe_unused]] auto &session_ = *impl_->session_;

    if (session_.handle_catalog_room_message(type, data, size)) {
        return;
    }

    const auto kind = static_cast<msg>(type);
    dispatch_room_entry(kind, data, size);
    dispatch_room_script(kind, data, size);
    dispatch_room_bots(kind, data, size);
    dispatch_room_items(kind, data, size);
}
} // namespace manotete::game::net
