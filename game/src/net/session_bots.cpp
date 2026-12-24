#include "manotete/game/net/session_bots.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_bots::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_bots::session_bots(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_bots::~session_bots() = default;

namespace {
/// Conversation lines the session keeps for the admin windows; once the list
/// grows past it the oldest lines drop, so an overnight room cannot grow this
/// machine's memory without bound.
constexpr std::size_t bot_log_limit = 2000;

/// Conversation lines one history answer carries; the admin window stacks
/// pages of this size behind its "view more" control.
constexpr std::uint16_t bot_history_page = 20;

/// Publishes the files of the local character a bot was just added from, so
/// the room catalogues them under this peer the way it does for a claim.
/// @throws std::bad_alloc when allocating state or buffers.
} // namespace

void session_bots::offer_bot_character() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.bot_offer_pending.empty()) {
        return;
    }

    const std::string character_id = std::move(ctx.bot_offer_pending);
    ctx.bot_offer_pending.clear();

    const data::character *found = library_character(*ctx.game, character_id);

    if (found == nullptr) {
        return;
    }

    const std::uint32_t owner = session_.self_resource_owner();

    for (const manifest_file &file : character_manifest(*found)) {
        session_.queue_offer(file.rel, file.kind, owner);
    }

    session_.queue_manifest();
}

void session_bots::send_bot_add(const message_claim &claim) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    session_.client_send(msg::BotAdd, &claim, sizeof(claim));
}

void session_bots::send_bot_list_request() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_bot_request request{};
    session_.client_send(msg::BotListRequest, &request, sizeof(request));
}

void session_bots::send_bot_history_request(
    const play::bot_history_ref &request) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    message_bot_request message{};
    message.player_id = request.player_id;
    message.before_ordinal = request.ordinal;
    message.count = bot_history_page;

    session_.client_send(msg::BotHistoryRequest, &message, sizeof(message));
}

void session_bots::handle_bot_list(const message_bot_list &list) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<bot_info> bots;

    bots.reserve(std::min<std::uint32_t>(list.count, max_players));

    for (std::uint32_t index = 0; index < list.count && index < max_players;
         ++index) {
        const message_bot_state &bot = list.bots.at(index);

        // A row outside the known statuses is skipped rather than dropping
        // the whole snapshot, which the rest of the room cannot resend.
        if (bot.status > static_cast<std::uint8_t>(bot_status::Removed)) {
            continue;
        }

        bot_info row;
        row.player_id = bot.player_id;
        row.status = static_cast<bot_status>(bot.status);
        row.context_tokens = bot.context_tokens;
        row.cache_permille = bot.cache_permille;

        row.character_name = std::string(wire_text(bot.character_name));

        bots.push_back(std::move(row));
    }

    ctx.bots = std::move(bots);
}

void session_bots::handle_bot_state(const message_bot_state &bot) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (bot.status > static_cast<std::uint8_t>(bot_status::Removed)) {
        return;
    }

    const auto status = static_cast<bot_status>(bot.status);

    const auto found = std::ranges::find_if(
        ctx.bots, [id = bot.player_id](const bot_info &row) {
            return row.player_id == id;
        });

    if (status == bot_status::Removed) {
        if (found != ctx.bots.end()) {
            ctx.bots.erase(found);
        }

        // A removed bot leaves nothing behind: its conversation would
        // describe a player the list can no longer show.
        const auto log_end =
            std::ranges::remove_if(
                ctx.bot_log,
                [id = bot.player_id](const bot_log_entry &entry) {
                    return entry.player_id == id;
                })
                .begin();

        ctx.bot_log.erase(log_end, ctx.bot_log.end());
        return;
    }

    const bool known = found != ctx.bots.end();

    if (!known) {
        bot_info row;
        row.player_id = bot.player_id;
        ctx.bots.push_back(std::move(row));
    }

    bot_info &stored = known ? *found : ctx.bots.back();

    stored.status = status;
    stored.context_tokens = bot.context_tokens;
    stored.cache_permille = bot.cache_permille;

    stored.character_name = std::string(wire_text(bot.character_name));
}

void session_bots::handle_bot_entry(const message_bot_entry &entry) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    // Every kind the room sends belongs to the conversation the admin reads,
    // the observed room events and heard broadcasts included; only a kind
    // byte from outside the protocol is dropped.
    if (entry.kind > static_cast<std::uint8_t>(bot_entry_kind::Observed)) {
        return;
    }

    bot_log_entry line;
    line.player_id = entry.player_id;
    line.ordinal = entry.ordinal;
    line.kind = static_cast<bot_entry_kind>(entry.kind);
    line.speaker = std::string(wire_text(entry.speaker));
    line.text = std::string(wire_text(entry.text));

    if (ctx.bot_log.size() >= bot_log_limit) {
        ctx.bot_log.erase(ctx.bot_log.begin());
    }

    ctx.bot_log.push_back(std::move(line));
}

void session_bots::handle_bot_result(const message_bot_result &result) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (result.reason > static_cast<std::uint8_t>(bot_add_reason::NotAdmin)) {
        return;
    }

    const bool accepted = result.ok != 0;

    ctx.bot_result_seen = true;

    ctx.bot_result = accepted ? bot_add_reason::None
                              : static_cast<bot_add_reason>(result.reason);

    if (accepted) {
        session_.offer_bot_character();
    } else {
        ctx.bot_offer_pending.clear();
    }
}
} // namespace manotete::game::net
