#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
namespace {
/** Wire-clipped copy of one conversation line, so a long utterance cannot
    overflow the entry message; the cut follows code points, never bytes. */
std::string_view clip_entry_text(std::string_view text) {
    const std::size_t limit = bot_entry_capacity - 1;

    if (text.size() <= limit) {
        return text;
    }

    std::size_t end = 0;

    while (end < text.size()) {
        const std::size_t next = engine::core::utf8_next(text, end);

        if (next > limit) {
            break;
        }

        end = next;
    }

    return text.substr(0, end);
}

/** Sends one bot entry message to every admin window. */
void bot_send_entry(server_state &state, const message_bot_entry &message) {
    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotEntry, &message, sizeof(message));
        }
    }
}
} // namespace

message_bot_state bot_state_of(const server_bot &bot) {
    message_bot_state result{};
    result.player_id = bot.player_id;
    result.context_tokens = bot.context_tokens;

    result.cache_permille = static_cast<std::uint16_t>(std::min<std::uint32_t>(
        bot.cache_permille, std::numeric_limits<std::uint16_t>::max()));

    result.status = static_cast<std::uint8_t>(bot.status);

    wire_copy(result.character_name, sizeof(result.character_name),
              bot.character_name);

    return result;
}

void bot_announce(server_state &state, const server_bot &bot) {
    const message_bot_state message = bot_state_of(bot);

    for (const server_peer &peer : state.peers) {
        if (holds_slot(peer) && peer.admin) {
            state.send(peer.id, msg::BotState, &message, sizeof(message));
        }
    }
}

void bot_push_entry(server_state &state, server_bot &bot, bot_entry_kind kind,
                    const bot_entry_speech &speech) {
    const std::uint32_t ordinal = bot.next_ordinal++;

    bot_context_entry entry;
    entry.kind = kind;
    entry.speaker = std::string(speech.speaker);
    entry.text = std::string(speech.text);
    entry.ordinal = ordinal;
    bot.context.push_back(std::move(entry));

    /** A script playback feeds a line per beat and calls nothing, so nothing
        folds meanwhile and the tail needs its own ceiling. */
    bot_cap_unfolded(bot);

    message_bot_entry message{};
    message.player_id = bot.player_id;
    message.ordinal = ordinal;
    message.kind = static_cast<std::uint8_t>(kind);
    wire_copy(message.speaker, sizeof(message.speaker), speech.speaker);
    wire_copy(message.text, sizeof(message.text), clip_entry_text(speech.text));

    bot_send_entry(state, message);
}

void bot_announce_list(server_state &state, std::uint32_t to_peer) {
    message_bot_list message{};
    const std::size_t count = std::min(state.bots.size(), max_players);
    message.count = static_cast<std::uint32_t>(count);

    std::ranges::transform(
        state.bots | std::views::take(count), message.bots,
        [](const server_bot &bot) { return bot_state_of(bot); });

    state.send(to_peer, msg::BotList, &message, sizeof(message));
}

void bot_send_history(server_state &state, std::uint32_t to_peer,
                      const message_bot_request &request) {
    server_bot *bot = bot_find(state, request.player_id);

    if (bot == nullptr) {
        return;
    }

    const std::vector<bot_context_entry> &context = bot->context;

    std::size_t end = context.size();

    while (end > 0 && context[end - 1].ordinal >= request.before_ordinal) {
        --end;
    }

    const std::size_t count = request.count;
    const std::size_t begin = end > count ? end - count : 0;

    for (std::size_t index = begin; index < end; ++index) {
        const bot_context_entry &entry = context[index];

        message_bot_entry message{};
        message.player_id = bot->player_id;
        message.ordinal = entry.ordinal;
        message.kind = static_cast<std::uint8_t>(entry.kind);
        wire_copy(message.speaker, sizeof(message.speaker), entry.speaker);

        wire_copy(message.text, sizeof(message.text),
                  clip_entry_text(entry.text));

        state.send(to_peer, msg::BotEntry, &message, sizeof(message));
    }
}
} // namespace manotete::game::net
