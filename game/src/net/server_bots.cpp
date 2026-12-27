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
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_standing.h"
#include "manotete/game/net/server_state.h"

namespace manotete::game::net {
struct server_bots::impl {
    std::vector<server_bot> bots;
    std::uint32_t next_bot_id = bot_player_id_base;

    /// The online chat model the room's brains call; empty when the room runs
    /// without computer players.
    std::string bots_provider;

    std::string bots_model;
    std::string bots_key;

    /// One worker pool for the bots' model calls; the brains submit and poll
    /// their own completion slots.
    std::unique_ptr<engine::core::task_pool> bot_tasks;

    /// Bot-published host files hashed on a worker; the server thread registers
    /// them in batch order before the next admission pass.
    std::mutex bot_publish_mutex;

    std::deque<bot_publish_batch> bot_publish_done;
};

server_bots::server_bots() : impl_(std::make_unique<impl>()) {}

server_bots::~server_bots() = default;

std::vector<server_bot> &server_bots::bots() { return impl_->bots; }

const std::vector<server_bot> &server_bots::bots() const { return impl_->bots; }

std::uint32_t &server_bots::next_bot_id() { return impl_->next_bot_id; }

const std::uint32_t &server_bots::next_bot_id() const {
    return impl_->next_bot_id;
}

std::string &server_bots::bots_provider() { return impl_->bots_provider; }

const std::string &server_bots::bots_provider() const {
    return impl_->bots_provider;
}

std::string &server_bots::bots_model() { return impl_->bots_model; }

const std::string &server_bots::bots_model() const { return impl_->bots_model; }

std::string &server_bots::bots_key() { return impl_->bots_key; }

const std::string &server_bots::bots_key() const { return impl_->bots_key; }

std::unique_ptr<engine::core::task_pool> &server_bots::bot_tasks() {
    return impl_->bot_tasks;
}

const std::unique_ptr<engine::core::task_pool> &server_bots::bot_tasks() const {
    return impl_->bot_tasks;
}

std::mutex &server_bots::bot_publish_mutex() {
    return impl_->bot_publish_mutex;
}

const std::mutex &server_bots::bot_publish_mutex() const {
    return impl_->bot_publish_mutex;
}

std::deque<bot_publish_batch> &server_bots::bot_publish_done() {
    return impl_->bot_publish_done;
}

const std::deque<bot_publish_batch> &server_bots::bot_publish_done() const {
    return impl_->bot_publish_done;
}

void server_state::bot_refuse(std::uint32_t admin_peer,
                              bot_add_reason reason) const {
    message_bot_result result{};
    result.ok = 0;
    result.reason = static_cast<std::uint8_t>(reason);
    send(admin_peer, msg::BotResult, &result, sizeof(result));
}

std::string bot_display_name(const server_bot &bot) {
    return std::string(engine::i18n::tr(engine::i18n::key::botsNamePrefix))
        .append(" ")
        .append(bot.character_name);
}

void server_state::bot_mirror_role(const server_bot &bot) {
    server_role *role = bot_held_role(bot);

    if (role == nullptr) {
        return;
    }

    role->info.scene = bot.info.scene;
    role->info.expression = bot.info.expression;
}

const data::character *
server_state::library_character_find(std::string_view character_id) const {
    return library_character(*owner()->context().game, character_id);
}

void server_state::bot_add(const message_claim &claim,
                           std::uint32_t admin_peer) {
    const server_peer *admin = peer_find(admin_peer);

    if (admin == nullptr || !admin->admin) {
        bot_refuse(admin_peer, bot_add_reason::NotAdmin);
        return;
    }

    if (!owner()->context().bots_allowed) {
        bot_refuse(admin_peer, bot_add_reason::NotEnabled);
        return;
    }

    if (bots_provider().empty() || bots_model().empty()) {
        bot_refuse(admin_peer, bot_add_reason::NoConfig);
        return;
    }

    if (admit_member(false, member_count(), owner()->room().capacity) ==
        join_admission::Full) {
        bot_refuse(admin_peer, bot_add_reason::Capacity);
        return;
    }

    server_bot bot;
    bot.player_id = next_bot_id()++;

    const auto make_uuid = [] {
        return std::string{"bot-"} +
               engine::platform::file::file_io::random_token(24);
    };

    bot.player_uuid = make_uuid();

    while (std::ranges::any_of(bots(), [&bot](const server_bot &existing) {
        return existing.player_uuid == bot.player_uuid;
    })) {
        bot.player_uuid = make_uuid();
    }

    if (room_host_roles()) {
        server_role *role = role_find(wire_text(claim.character_id));

        if (role == nullptr || (role->unique && role->holder != 0)) {
            bot_refuse(admin_peer, bot_add_reason::CharacterUnavailable);
            return;
        }

        bot.character_id = role->character_id;
        bot.character_name = role->name;
        bot.color = role->color;

        bot.role_index = static_cast<std::size_t>(role - roles().data());
    } else {
        bot.character_id = std::string(wire_text(claim.character_id));

        bot.character_name = std::string(wire_text(claim.character_name));

        bot.color = {claim.color.at(0), claim.color.at(1), claim.color.at(2)};

        if (admin_peer == owner()->room().self_id &&
            library_character_find(bot.character_id) != nullptr) {
            bot.resource_peer = 0;
        } else {
            bot.resource_peer = admin_peer;
        }
    }

    if (bot.character_id.empty()) {
        bot_refuse(admin_peer, bot_add_reason::CharacterUnavailable);
        return;
    }

    bot.info.id = bot.player_id;
    bot.info.resource_owner = bot.resource_peer;
    bot.info.scene = no_scene_wire;
    bot.info.bot = 1;
    server_bot_ops::bot_refresh_identity(bot);

    bots().push_back(std::move(bot));
    server_bot &stored = bots().back();

    if (room_host_roles()) {
        server_role *role = role_find(stored.character_id);

        if (role != nullptr) {
            bot_take_role(stored, *role);
        }
    }

    if (!room_host_roles() && stored.resource_peer == 0) {
        bot_publish_character(stored.character_id);
    }

    message_bot_result result{};
    result.ok = 1;
    send(admin_peer, msg::BotResult, &result, sizeof(result));

    bot_announce(stored);

    engine::core::log_info(engine::i18n::key::logBotsAdded,
                           bot_display_name(stored).c_str());
}

void server_state::bot_remove(std::uint32_t player_id) {
    server_bot *bot = bot_find(player_id);

    if (bot == nullptr) {
        return;
    }

    server_bot_ops::bot_brain_detach(*bot);

    // The audio this bot still had playing ends with it, so the other bots
    // stop waiting on it and its own deferrals die with the brain.
    voice_stream_forget_speaker(player_id);

    server_bot_ops::bot_reset_voice_wait(*bot);

    const std::string display = bot_display_name(*bot);
    const bool held_role = bot_held_role(*bot) != nullptr;

    // A bot removed while still waiting for its character never stood in the
    // room, so the others never saw it join and must not see it leave.
    if (bot_in_room(bot->status)) {
        bot_observe_leave(bot->character_name, bot->player_id);
    }

    item_bot_removed(*bot);

    if (held_role && bot->role_index.has_value()) {
        roles_release(roles().at(*bot->role_index));
    }

    // The group the removed bot anchored survives it the way a person's does:
    // a held unique role above already handed its members to the character's
    // presence, so this only re-keys groups with nothing to inherit them onto
    // one of the remaining members, and a kick never scatters them.
    standing_leave(bot->info);

    // The admin windows learn the row is gone the same way they learned it
    // exists: one statistics message, this time with the removed status.
    message_bot_state removed = bot_state_of(*bot);

    removed.status = static_cast<std::uint8_t>(bot_status::Removed);

    for (const server_peer &peer : peers()) {
        if (holds_slot(peer) && peer.admin) {
            send(peer.id, msg::BotState, &removed, sizeof(removed));
        }
    }

    bots().erase(bots().begin() +
                 static_cast<std::ptrdiff_t>(bot - bots().data()));

    engine::core::log_info(engine::i18n::key::logBotsRemoved, display.c_str());

    if (held_role) {
        roles_broadcast();
    }

    broadcast_room();
}

void server_state::bot_fill_room(message_room_state &room) const {
    for (const server_bot &bot : bots()) {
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

server_bot *server_state::bot_find(std::uint32_t player_id) {
    for (server_bot &bot : bots()) {
        if (bot.player_id == player_id) {
            return &bot;
        }
    }

    return nullptr;
}

void server_state::bot_update() {
    collect_bot_publishes();

    for (server_bot &bot : bots()) {
        if (bot.status == bot_status::WaitingSync) {
            bot_enter(bot);
        }
    }

    // A playback silences the bots: a deferred move or a scheduled answer must
    // not fire over the script, so only the brain update runs, which drops a
    // finished call instead of publishing it.
    const bool script_running = script_playback().active;

    for (server_bot &bot : bots()) {
        if (bot.status == bot_status::Joined ||
            bot.status == bot_status::Thinking) {
            // The voice and preset paths self-heal every frame the way a
            // human player's character does, so a recording that reached the
            // room after the bot entered still reaches its speech.
            bot_resolve_media_paths(bot);

            if (!script_running) {
                bot_speech_update(bot);
            }

            bot_brain_update(bot);
        }
    }
}

void server_state::handle_bot_add(server_peer &peer,
                                  const message_claim &claim) {
    if (!holds_slot(peer)) {
        return;
    }

    bot_add(claim, peer.id);
}

void server_state::handle_bot_list(server_peer &peer) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_announce_list(peer.id);
}

void server_state::handle_bot_history(server_peer &peer,
                                      const message_bot_request &request) {
    if (!holds_slot(peer) || !peer.admin) {
        return;
    }

    bot_send_history(peer.id, request);
}

join_admission admit_member(bool already_joined, std::uint32_t members,
                            std::uint32_t capacity) {
    if (already_joined) {
        return join_admission::AlreadyMember;
    }

    return members < capacity ? join_admission::Joined : join_admission::Full;
}

std::uint32_t member_slots(const std::vector<server_peer> &peers,
                           const std::vector<server_bot> &bots) {
    const auto slots =
        std::ranges::count_if(peers, [](const server_peer &peer) {
            return holds_slot(peer) && peer.joined;
        });

    return static_cast<std::uint32_t>(slots) +
           static_cast<std::uint32_t>(bots.size());
}

std::uint32_t server_state::member_count() const {
    return member_slots(peers(), bots());
}
} // namespace manotete::game::net
