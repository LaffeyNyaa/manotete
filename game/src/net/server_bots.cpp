#include "manotete/game/net/server_bots.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_internal.h"
#include "manotete/game/net/server_internal.h"
#include "manotete/game/net/server_standing.h"

namespace manotete::game::net {
namespace {
/// Tells the admin that the room refused one computer player, so its window
/// shows the localized refusal instead of a silent nothing.
void bot_refuse(server_state &state, std::uint32_t admin_peer,
                bot_add_reason reason) {
    message_bot_result result{};
    result.ok = 0;
    result.reason = static_cast<std::uint8_t>(reason);
    state.send(admin_peer, msg::BotResult, &result, sizeof(result));
}
} // namespace

std::string bot_display_name(const server_bot &bot) {
    return std::string(engine::i18n::tr(engine::i18n::key::botsNamePrefix))
        .append(" ")
        .append(bot.character_name);
}

void bot_mirror_role(server_state &state, const server_bot &bot) {
    server_role *role = bot_held_role(state, bot);

    if (role == nullptr) {
        return;
    }

    role->info.scene = bot.info.scene;
    role->info.expression = bot.info.expression;
}

const data::character *library_character_find(const server_state &state,
                                              std::string_view character_id) {
    return library_character(*state.owner->game, character_id);
}

void bot_add(server_state &state, const message_claim &claim,
             std::uint32_t admin_peer) {
    const server_peer *admin = peer_find(state, admin_peer);

    if (admin == nullptr || !admin->admin) {
        bot_refuse(state, admin_peer, bot_add_reason::NotAdmin);
        return;
    }

    if (!state.owner->bots_allowed) {
        bot_refuse(state, admin_peer, bot_add_reason::NotEnabled);
        return;
    }

    if (state.bots_provider.empty() || state.bots_model.empty()) {
        bot_refuse(state, admin_peer, bot_add_reason::NoConfig);
        return;
    }

    if (admit_member(false, member_count(state), state.owner->capacity) ==
        join_admission::Full) {
        bot_refuse(state, admin_peer, bot_add_reason::Capacity);
        return;
    }

    server_bot bot;
    bot.player_id = state.next_bot_id++;

    if (state.host_characters) {
        server_role *role = role_find(state, wire_text(claim.character_id));

        if (role == nullptr || (role->unique && role->holder != 0)) {
            bot_refuse(state, admin_peer, bot_add_reason::CharacterUnavailable);
            return;
        }

        bot.character_id = role->character_id;
        bot.character_name = role->name;
        bot.color = role->color;

        bot.role_index = static_cast<std::size_t>(role - state.roles.data());
    } else {
        bot.character_id = std::string(wire_text(claim.character_id));

        bot.character_name = std::string(wire_text(claim.character_name));

        bot.color = {claim.color.at(0), claim.color.at(1), claim.color.at(2)};

        if (admin_peer == state.owner->self_id &&
            library_character_find(state, bot.character_id) != nullptr) {
            bot.resource_peer = 0;
        } else {
            bot.resource_peer = admin_peer;
        }
    }

    if (bot.character_id.empty()) {
        bot_refuse(state, admin_peer, bot_add_reason::CharacterUnavailable);
        return;
    }

    bot.info.id = bot.player_id;
    bot.info.resource_owner = bot.resource_peer;
    bot.info.scene = no_scene_wire;
    bot.info.bot = 1;
    bot_refresh_identity(bot);

    state.bots.push_back(std::move(bot));
    server_bot &stored = state.bots.back();

    if (state.host_characters) {
        server_role *role = role_find(state, stored.character_id);

        if (role != nullptr) {
            bot_take_role(state, stored, *role);
        }
    }

    if (!state.host_characters && stored.resource_peer == 0) {
        bot_publish_character(state, stored.character_id);
    }

    message_bot_result result{};
    result.ok = 1;
    state.send(admin_peer, msg::BotResult, &result, sizeof(result));

    bot_announce(state, stored);

    engine::core::log_info(engine::i18n::key::logBotsAdded,
                           bot_display_name(stored).c_str());
}

void bot_remove(server_state &state, std::uint32_t player_id) {
    server_bot *bot = bot_find(state, player_id);

    if (bot == nullptr) {
        return;
    }

    bot_brain_detach(*bot);

    // The audio this bot still had playing ends with it, so the other bots
    // stop waiting on it and its own deferrals die with the brain.
    server_detail::voice_stream_forget_speaker(state, player_id);

    bot_reset_voice_wait(*bot);

    const std::string display = bot_display_name(*bot);
    const bool held_role = bot_held_role(state, *bot) != nullptr;

    // A bot removed while still waiting for its character never stood in the
    // room, so the others never saw it join and must not see it leave.
    if (bot_in_room(bot->status)) {
        bot_observe_leave(state, bot->character_name, bot->player_id);
    }

    if (held_role && bot->role_index.has_value()) {
        roles_release(state, state.roles.at(*bot->role_index));
    }

    // The group the removed bot anchored survives it the way a person's does:
    // a held unique role above already handed its members to the character's
    // presence, so this only re-keys groups with nothing to inherit them onto
    // one of the remaining members, and a kick never scatters them.
    standing_leave(state, bot->info);

    // The admin windows learn the row is gone the same way they learned it
    // exists: one statistics message, this time with the removed status.
    message_bot_state removed = bot_state_of(*bot);

    removed.status = static_cast<std::uint8_t>(bot_status::Removed);

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotState, &removed, sizeof(removed));
        }
    }

    state.bots.erase(state.bots.begin() +
                     static_cast<std::ptrdiff_t>(bot - state.bots.data()));

    engine::core::log_info(engine::i18n::key::logBotsRemoved, display.c_str());

    if (held_role) {
        roles_broadcast(state);
    }

    broadcast_room(state);
}

void bot_fill_room(const server_state &state, message_room_state &room) {
    for (const server_bot &bot : state.bots) {
        if (bot.info.joined == 0 || room.count >= max_players) {
            continue;
        }

        room.players.at(room.count++) = bot.info;
    }
}

std::vector<std::uint32_t> orphaned_bot_ids(const std::vector<server_bot> &bots,
                                            std::uint32_t provider_peer) {
    std::vector<std::uint32_t> ids;

    if (provider_peer == 0) {
        return ids;
    }

    std::ranges::transform(
        bots | std::views::filter([provider_peer](const server_bot &bot) {
            return bot.status == bot_status::WaitingSync &&
                   bot.resource_peer == provider_peer;
        }),
        std::back_inserter(ids),
        [](const server_bot &bot) { return bot.player_id; });

    return ids;
}

server_bot *bot_find(server_state &state, std::uint32_t player_id) {
    for (server_bot &bot : state.bots) {
        if (bot.player_id == player_id) {
            return &bot;
        }
    }

    return nullptr;
}

void bot_update(server_state &state) {
    collect_bot_publishes(state);

    for (server_bot &bot : state.bots) {
        if (bot.status == bot_status::WaitingSync) {
            bot_enter(state, bot);
        }
    }

    // A playback silences the bots: a deferred move or a scheduled answer must
    // not fire over the script, so only the brain update runs, which drops a
    // finished call instead of publishing it.
    const bool script_running = state.script_playback.active;

    for (server_bot &bot : state.bots) {
        if (bot.status == bot_status::Joined ||
            bot.status == bot_status::Thinking) {
            // The voice and preset paths self-heal every frame the way a
            // human player's character does, so a recording that reached the
            // room after the bot entered still reaches its speech.
            bot_resolve_media_paths(state, bot);

            if (!script_running) {
                bot_speech_update(state, bot);
            }

            bot_brain_update(state, bot);
        }
    }
}

namespace server_detail {
void handle_bot_add(server_state &state, server_peer &peer,
                    const message_claim &claim) {
    if (!holds_slot(peer)) {
        return;
    }

    bot_add(state, claim, peer.id);
}

void handle_bot_list(server_state &state, server_peer &peer) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_announce_list(state, peer.id);
}

void handle_bot_history(server_state &state, server_peer &peer,
                        const message_bot_request &request) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_send_history(state, peer.id, request);
}
} // namespace server_detail

std::uint32_t member_slots(const std::vector<server_peer> &peers,
                           const std::vector<server_bot> &bots) {
    const auto slots =
        std::ranges::count_if(peers, [](const server_peer &peer) {
            return holds_slot(peer) && peer.joined;
        });

    return static_cast<std::uint32_t>(slots) +
           static_cast<std::uint32_t>(bots.size());
}

std::uint32_t member_count(const server_state &state) {
    return member_slots(state.peers, state.bots);
}
} // namespace manotete::game::net
