#include "mano/game/net/session.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <string>
#include <vector>

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/net/protocol.h"

namespace mano::game::net {
namespace {

/** Conversation lines the session keeps for the admin windows; once the list
    grows past it the oldest lines drop, so an overnight room cannot grow this
    machine's memory without bound. */
constexpr std::size_t bot_log_limit = 2000;

/** Conversation lines one history answer carries; the admin window stacks
    pages of this size behind its "view more" control. */
constexpr std::uint16_t bot_history_page = 20;

/** Queues one file of a bot's character for hashing and offering, the same
    path the claim flow queues its own files through. */
void queue_bot_offer(session &session_data, const std::string &rel,
                     resource_kind kind, std::uint32_t owner) {
    if (rel.empty() || session_data.self_id == 0) {
        return;
    }

    offer_job job;
    job.path = core::absolute_path(*session_data.game, rel);

    if (job.path.empty()) {
        return;
    }

    job.kind = static_cast<std::uint8_t>(kind);
    job.owner = owner;
    job.rel = rel;
    session_data.offer_queue.push_back(std::move(job));
    session_data.manifest_sent = false;
}

/** Publishes the files of the local character a bot was just added from, so
    the room catalogues them under this peer the way it does for a claim. */
void offer_bot_character(session &session_data) {
    if (session_data.bot_offer_pending.empty()) {
        return;
    }

    const std::string character_id = std::move(session_data.bot_offer_pending);
    session_data.bot_offer_pending.clear();

    const std::vector<data::character> &characters =
        session_data.game->data->characters();

    const auto found =
        std::find_if(characters.begin(), characters.end(),
                     [&character_id](const data::character &entry) {
                         return entry.id == character_id;
                     });

    if (found == characters.end()) {
        return;
    }

    const std::uint32_t owner = self_resource_owner(session_data);

    queue_bot_offer(session_data,
                    std::format("characters/{}/character.json", found->id),
                    resource_kind::CharacterJson, owner);

    for (const data::expression &entry : found->expressions) {
        queue_bot_offer(session_data, entry.sprite,
                        resource_kind::CharacterSprite, owner);
    }

    if (!found->voice.empty()) {
        queue_bot_offer(session_data, found->voice,
                        resource_kind::CharacterVoice, owner);
    }

    for (const data::preset &preset_data : found->presets) {
        if (!preset_data.voice.empty()) {
            queue_bot_offer(session_data, preset_data.voice,
                            resource_kind::CharacterPresetVoice, owner);
        }
    }

    queue_manifest(session_data);
}

} // namespace

void send_bot_add(session &session_data, const message_claim &claim) {
    client_send(session_data, msg::BotAdd, &claim, sizeof(claim));
}

void send_bot_list_request(session &session_data) {
    message_bot_request request{};
    client_send(session_data, msg::BotListRequest, &request, sizeof(request));
}

void send_bot_history_request(session &session_data, std::uint32_t player_id,
                              std::uint32_t before_ordinal) {
    message_bot_request request{};
    request.player_id = player_id;
    request.before_ordinal = before_ordinal;
    request.count = bot_history_page;

    client_send(session_data, msg::BotHistoryRequest, &request,
                sizeof(request));
}

void handle_bot_list(session &session_data, const message_bot_list &list) {
    std::vector<bot_info> bots;

    bots.reserve(std::min<std::uint32_t>(list.count, max_players));

    for (std::uint32_t index = 0; index < list.count && index < max_players;
         ++index) {
        const message_bot_state &bot = list.bots[index];

        /** A row outside the known statuses is skipped rather than dropping
            the whole snapshot, which the rest of the room cannot resend. */
        if (bot.status > static_cast<std::uint8_t>(bot_status::Removed)) {
            continue;
        }

        bot_info row;
        row.player_id = bot.player_id;
        row.status = static_cast<bot_status>(bot.status);
        row.context_tokens = bot.context_tokens;
        row.cache_permille = bot.cache_permille;

        row.character_name =
            std::string(wire_text(bot.character_name, name_capacity));

        bots.push_back(std::move(row));
    }

    session_data.bots = std::move(bots);
}

void handle_bot_state(session &session_data, const message_bot_state &bot) {
    if (bot.status > static_cast<std::uint8_t>(bot_status::Removed)) {
        return;
    }

    const bot_status status = static_cast<bot_status>(bot.status);

    const auto found =
        std::find_if(session_data.bots.begin(), session_data.bots.end(),
                     [id = bot.player_id](const bot_info &row) {
                         return row.player_id == id;
                     });

    if (status == bot_status::Removed) {
        if (found != session_data.bots.end()) {
            session_data.bots.erase(found);
        }

        /** A removed bot leaves nothing behind: its conversation would
            describe a player the list can no longer show. */
        const auto log_end = std::remove_if(
            session_data.bot_log.begin(), session_data.bot_log.end(),
            [id = bot.player_id](const bot_log_entry &entry) {
                return entry.player_id == id;
            });

        session_data.bot_log.erase(log_end, session_data.bot_log.end());
        return;
    }

    const bool known = found != session_data.bots.end();

    if (!known) {
        bot_info row;
        row.player_id = bot.player_id;
        session_data.bots.push_back(std::move(row));
    }

    bot_info &stored = known ? *found : session_data.bots.back();

    stored.status = status;
    stored.context_tokens = bot.context_tokens;
    stored.cache_permille = bot.cache_permille;

    stored.character_name =
        std::string(wire_text(bot.character_name, name_capacity));
}

void handle_bot_entry(session &session_data, const message_bot_entry &entry) {
    /** Every kind the room sends belongs to the conversation the admin reads,
        the observed room events and heard broadcasts included; only a kind
        byte from outside the protocol is dropped. */
    if (entry.kind > static_cast<std::uint8_t>(bot_entry_kind::Observed)) {
        return;
    }

    bot_log_entry line;
    line.player_id = entry.player_id;
    line.ordinal = entry.ordinal;
    line.kind = static_cast<bot_entry_kind>(entry.kind);
    line.speaker = std::string(wire_text(entry.speaker, name_capacity));
    line.text = std::string(wire_text(entry.text, bot_entry_capacity));

    if (session_data.bot_log.size() >= bot_log_limit) {
        session_data.bot_log.erase(session_data.bot_log.begin());
    }

    session_data.bot_log.push_back(std::move(line));
}

void handle_bot_result(session &session_data,
                       const message_bot_result &result) {
    if (result.reason > static_cast<std::uint8_t>(bot_add_reason::NotAdmin)) {
        return;
    }

    const bool accepted = result.ok != 0;

    session_data.bot_result_seen = true;

    session_data.bot_result = accepted
                                  ? bot_add_reason::None
                                  : static_cast<bot_add_reason>(result.reason);

    if (accepted) {
        offer_bot_character(session_data);
    } else {
        session_data.bot_offer_pending.clear();
    }
}

} // namespace mano::game::net
