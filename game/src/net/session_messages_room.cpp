#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <ranges>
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
#include "manotete/game/net/session_messages_internal.h"
#include "manotete/game/net/session_room_routes.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
namespace {
/// Resolves one script asset the room catalogued; empty when it did not arrive
/// yet, in which case the line simply draws without it.
std::string script_asset_path(const session &session_data,
                              std::string_view rel) {
    if (rel.empty()) {
        return {};
    }

    if (const resource_entry *entry = session_data.resources->find_rel(0, rel);
        entry != nullptr && entry->available) {
        return entry->path;
    }

    return {};
}

/// Turns one broadcast script line into the staged line the play screen draws,
/// resolving every relative file against the room catalog.
play::script_line staged_script_line(const session &session_data,
                                     const message_script_line &message) {
    play::script_line line;

    line.background =
        script_asset_path(session_data, wire_text(message.background));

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
        [&session_data](const message_script_actor &source) {
            play::script_actor actor;

            actor.sprite =
                script_asset_path(session_data, wire_text(source.sprite));

            actor.position = source.position;
            actor.humanoid = source.humanoid != 0;

            return actor;
        });

    return line;
}

void apply_roles(session &session_data, const message_roles &payload) {
    session_data.role_catalog.clear();

    const std::vector<data::character> &characters =
        session_data.game->data->characters();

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

        if (session_data.host) {
            for (std::size_t local = 0; local < characters.size(); ++local) {
                if (characters.at(local).id != role.id) {
                    continue;
                }

                role.has_local = true;
                role.local_index = local;

                if (!characters.at(local).expressions.empty()) {
                    role.preview = core::absolute_path(
                        *session_data.game,
                        characters.at(local).expressions.front().sprite);
                }

                break;
            }
        }

        session_data.role_catalog.push_back(std::move(role));
    }

    refresh_role_previews(session_data);
}

void apply_welcome(session &session_data, const message_welcome &welcome) {
    session_data.self_id = welcome.player_id;

    session_data.room_name = std::string(wire_text(welcome.room_name));

    session_data.map_id = std::string(wire_text(welcome.map_id));

    session_data.map_name = std::string(wire_text(welcome.map_name));

    session_data.capacity = welcome.capacity;
    session_data.voice_synthesis = welcome.voice_synthesis != 0;
    session_data.voice_translation = welcome.voice_translation != 0;
    session_data.voice_backend.tts_online = welcome.voice_online != 0;
    session_data.voice_backend.mt_online = welcome.mt_online != 0;
    session_data.host_characters = welcome.host_characters != 0;
    session_data.bots_enabled = welcome.bots_enabled != 0;
    session_data.welcome_received = true;
    session_data.has_thumbnail_hash = welcome.has_thumbnail != 0;

    if (session_data.has_thumbnail_hash) {
        std::memcpy(session_data.thumbnail_hash.data(),
                    welcome.thumbnail.data(), hash_size);
    }

    if (session_data.host) {
        queue_manifest(session_data);
    }

    try_send_claim(session_data);
}

void apply_reject(session &session_data, const message_reject &reject) {
    set_error(session_data, wire_text(reject.reason));
}

void apply_room_closed(session &session_data,
                       const message_room_closed &closed) {
    session_data.joined = false;
    set_error(session_data, wire_text(closed.reason));
}

void apply_room_state_message(session &session_data,
                              const message_room_state &room) {
    apply_room_state(session_data, room);

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_room(room);
    }
}

/// Decodes the room snapshot out of its tag-length-value packet and applies it
/// as the old fixed struct used to be. A packet that does not parse is a
/// foreign or damaged one: the room keeps its previous snapshot rather than
/// applying a half-read roster.
void apply_room_state_packet(session &session_data, const void *data,
                             std::size_t size) {
    message_room_state room{};

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!decode_room_state(bytes, room)) {
        return;
    }

    apply_room_state_message(session_data, room);
}

void apply_roles_message(session &session_data, const message_roles &roles) {
    apply_roles(session_data, roles);
}

void apply_role_denied(session &session_data,
                       [[maybe_unused]] const message_role_denied &denied) {
    engine::core::log_warning(
        engine::i18n::key::logRoleRefused,
        static_cast<unsigned long long>(session_data.self_id));

    session_data.claim = {};
    session_data.claim_requested = false;
    session_data.claim_sent = false;
    session_data.current_stage = stage::Preview;
}

/// The restored lines follow the count header, so their span is bounded here
/// against that count instead of a fixed struct length.
void apply_role_history(session &session_data, const message_history &header,
                        const std::uint8_t *body, std::size_t body_size) {
    const std::size_t count =
        std::min<std::size_t>(header.count, history_restore_limit);

    if (body_size < count * sizeof(message_history_line)) {
        return;
    }

    restore_history(session_data,
                    std::bit_cast<const message_history_line *>(
                        std::bit_cast<std::uintptr_t>(body)),
                    count);
}

void apply_enter_accepted(session &session_data,
                          const message_enter_accepted &accepted) {
    session_data.enter_accepted = true;
    session_data.spawn_scene = accepted.scene;
    session_data.current_stage = stage::Playing;
    session_data.shown = {};
    session_data.dialog_active = false;
    session_data.dialog_voice = false;
    session_data.dialog_bot = false;
    session_data.wait_reason = accept_wait::None;
    session_data.wait_player = 0;
    session_data.wait_missing = 0;
    session_data.wait_status_received = false;

    engine::core::log_info(
        engine::i18n::key::logLoadingFinished,
        static_cast<unsigned long long>(session_data.players.size()));
}

void apply_wait_status(session &session_data,
                       const message_wait_status &status) {
    if (status.reason > static_cast<std::uint32_t>(accept_wait::VoicePrint)) {
        return;
    }

    session_data.wait_reason = static_cast<accept_wait>(status.reason);
    session_data.wait_player = status.player;
    session_data.wait_missing = status.missing;
    session_data.wait_status_received = true;
}

void apply_admin_result(session &session_data,
                        const message_admin_result &result) {
    session_data.admin_logged = result.ok != 0;
}

void apply_kicked(session &session_data, [[maybe_unused]] const void *data,
                  [[maybe_unused]] std::size_t size) {
    set_error(session_data, engine::i18n::key::netKicked);
}

void apply_ping(session &session_data, const message_ping &ping) {
    client_send(session_data, msg::Pong, &ping, sizeof(ping));
}

void apply_script_state_message(session &session_data,
                                const message_script_state &status) {
    if (status.active == 0) {
        play::apply_script_state(session_data, false, std::string_view{}, 0);
    } else {
        play::apply_script_state(session_data, true, wire_text(status.name),
                                 status.total_lines);
    }

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_script_state(status);
    }
}

void apply_script_line_message(session &session_data,
                               const message_script_line &line) {
    const play::script_line staged = staged_script_line(session_data, line);

    play::apply_script_line(session_data, staged);

    if (session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_script_line(line, staged);
    }
}

void apply_global_music_message(session &session_data,
                                const message_global_music &music) {
    apply_global_music(session_data, music.index);
}

void apply_chat_rejected_message(session &session_data,
                                 const message_chat_rejected &rejected) {
    handle_chat_rejected(session_data, rejected);
}

void apply_cooldown(session &session_data, const message_cooldown &cooldown) {
    if (cooldown.scene >= 0 && std::cmp_less(cooldown.scene, max_scenes)) {
        const std::uint64_t remaining =
            SDL_min(cooldown.remaining_ms, server_chat_cooldown_ms);

        session_data.cooldown_until.at(
            static_cast<std::size_t>(cooldown.scene)) =
            static_cast<std::uint64_t>(SDL_GetTicks()) + remaining;
    }

    session_data.chat_pending = false;
}

/// Applies one merged cooldown packet: an admin broadcast opens every scene's
/// cooldown in a single message instead of a per-scene stream.
void apply_cooldown_batch(session &session_data, const void *data,
                          std::size_t size) {
    std::vector<message_cooldown> batch;

    const engine::core::const_byte_span bytes{
        static_cast<const std::byte *>(data), size};

    if (!decode_cooldown_batch(bytes, batch)) {
        return;
    }

    for (const message_cooldown &cooldown : batch) {
        apply_cooldown(session_data, cooldown);
    }
}

void apply_bot_list(session &session_data, const message_bot_list &list) {
    handle_bot_list(session_data, list);
}

void apply_bot_state(session &session_data, const message_bot_state &bot) {
    handle_bot_state(session_data, bot);
}

void apply_bot_entry(session &session_data, const message_bot_entry &entry) {
    handle_bot_entry(session_data, entry);
}

void apply_bot_result(session &session_data, const message_bot_result &result) {
    handle_bot_result(session_data, result);
}

/// The room messages this client applies, keyed by wire value. A type absent
/// here either belongs to the catalog, upload and resource table or is not this
/// client's business at all: the chat, voice, broadcast and voice-status
/// traffic reaches `handle_chat_message` first, and the remainder are
/// acknowledgements only the serving room reads. Iteration order is irrelevant
/// because each value appears once.
constexpr std::array<room_route, 23> room_routes = {
    {
        {
            .type = msg::Welcome,
            .handler = room_trampoline<message_welcome, apply_welcome>,
        },
        {
            .type = msg::Reject,
            .handler = room_trampoline<message_reject, apply_reject>,
        },
        {
            .type = msg::RoomState,
            .handler = apply_room_state_packet,
        },
        {
            .type = msg::Roles,
            .handler = room_trampoline<message_roles, apply_roles_message>,
        },
        {
            .type = msg::RoleDenied,
            .handler = room_trampoline<message_role_denied, apply_role_denied>,
        },
        {
            .type = msg::RoleHistory,
            .handler = room_trampoline<message_history, apply_role_history>,
        },
        {
            .type = msg::EnterAccepted,
            .handler =
                room_trampoline<message_enter_accepted, apply_enter_accepted>,
        },
        {
            .type = msg::WaitStatus,
            .handler = room_trampoline<message_wait_status, apply_wait_status>,
        },
        {
            .type = msg::AdminResult,
            .handler =
                room_trampoline<message_admin_result, apply_admin_result>,
        },
        {
            .type = msg::Kicked,
            .handler = apply_kicked,
        },
        {
            .type = msg::Ping,
            .handler = room_trampoline<message_ping, apply_ping>,
        },
        {
            .type = msg::ScriptState,
            .handler = room_trampoline<message_script_state,
                                       apply_script_state_message>,
        },
        {
            .type = msg::ScriptLine,
            .handler =
                room_trampoline<message_script_line, apply_script_line_message>,
        },
        {
            .type = msg::ScriptList,
            .handler =
                room_trampoline<message_script_list, apply_room_script_list>,
        },
        {
            .type = msg::ScriptResult,
            .handler = room_trampoline<message_script_result,
                                       apply_room_script_result>,
        },
        {
            .type = msg::GlobalMusic,
            .handler = room_trampoline<message_global_music,
                                       apply_global_music_message>,
        },
        {
            .type = msg::ChatRejected,
            .handler = room_trampoline<message_chat_rejected,
                                       apply_chat_rejected_message>,
        },
        {
            .type = msg::Cooldown,
            .handler = apply_cooldown_batch,
        },
        {
            .type = msg::BotList,
            .handler = room_trampoline<message_bot_list, apply_bot_list>,
        },
        {
            .type = msg::BotState,
            .handler = room_trampoline<message_bot_state, apply_bot_state>,
        },
        {
            .type = msg::BotEntry,
            .handler = room_trampoline<message_bot_entry, apply_bot_entry>,
        },
        {
            .type = msg::BotResult,
            .handler = room_trampoline<message_bot_result, apply_bot_result>,
        },
        {
            .type = msg::RoomClosed,
            .handler = room_trampoline<message_room_closed, apply_room_closed>,
        },
    },
};

/// The handler for one wire value, or none when this client does not apply it.
/// The value is compared as a number so a peer cannot send a value outside the
/// enum and reach a conversion with no defined result.
room_handler room_handler_for(std::uint32_t type) {
    for (const room_route &route : room_routes) {
        if (static_cast<std::uint32_t>(route.type) == type) {
            return route.handler;
        }
    }

    return nullptr;
}
} // namespace

void handle_room_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size) {
    if (handle_catalog_room_message(session_data, type, data, size)) {
        return;
    }

    const room_handler handler = room_handler_for(type);

    if (handler == nullptr) {
        return;
    }

    handler(session_data, data, size);
}
} // namespace manotete::game::net
