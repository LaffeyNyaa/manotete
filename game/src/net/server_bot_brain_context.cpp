#include <cstddef>
#include <numeric>
#include <string>
#include <utility>

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
namespace {
/** The host bytes one retained context entry costs, close enough to what the
    vector holds to size the budget. */
std::size_t bot_entry_bytes(const bot_context_entry &entry) {
    return sizeof(bot_context_entry) + entry.speaker.size() + entry.text.size();
}

/** Drops the oldest folded context entries until the host-side copy fits its
    budget; the provider transcript already holds everything folded, while the
    entries the next fold still has to read are never touched, so an unfolded
    bundle that alone exceeds the budget survives whole. */
void bot_trim_context(server_bot &bot) {
    std::size_t bytes =
        std::accumulate(bot.context.begin(), bot.context.end(), std::size_t{0},
                        [](std::size_t total, const bot_context_entry &entry) {
                            return total + bot_entry_bytes(entry);
                        });

    std::size_t first = 0;

    while (bytes > bot_context_bytes && first < bot.context.size() &&
           bot.context.at(first).ordinal <= bot.folded_ordinal) {
        bytes -= bot_entry_bytes(bot.context.at(first));
        ++first;
    }

    if (first == 0) {
        return;
    }

    bot.context.erase(bot.context.begin(),
                      bot.context.begin() + static_cast<std::ptrdiff_t>(first));
}
} // namespace

/** Copies every context entry the transcript does not hold yet into it, in
    ordinal order: all lines the bot experienced since the last fold --heard
    utterances, observed events, the situational prompt, the not-spoken notice
    and the moderation-refused notice --bundle into one user message, so a
    round starts from a single message carrying everything it saw, while a
    reply folds as the assistant message it already was. Tool traffic is
    skipped because the brain appends its real provider messages itself when
    the call completes. Only the two notices that report a line never spoken
    fold as user lines: the model must learn what it said reached nobody or was
    refused, so it neither assumes it spoke nor repeats a refused line, while
    every other notice stays admin-window-only. A cooldown-rejected reply never
    reaches the context at all because the room says nothing about it to
    anybody, so it needs no line here. Once the watermark covers the entries,
    the host-side copy drops the oldest folded ones if it outgrew its budget,
    so only the admin window's retained history shrinks. */
void bot_fold_entries(server_bot &bot) {
    std::string lines;

    const auto flush_lines = [&bot, &lines] {
        if (lines.empty()) {
            return;
        }

        engine::online::chat_message message;
        message.role = "user";
        message.content = lines;
        bot.messages.push_back(std::move(message));

        lines.clear();
    };

    for (const bot_context_entry &entry : bot.context) {
        if (entry.ordinal <= bot.folded_ordinal) {
            continue;
        }

        std::string line;

        switch (entry.kind) {
        case bot_entry_kind::Heard:
            line = bot_heard_text(entry.speaker, entry.text);
            break;

        case bot_entry_kind::Situational:
        case bot_entry_kind::Observed:
            line = entry.text;
            break;

        case bot_entry_kind::Notice:
            if (entry.text == "botsNoticeNobody") {
                line = "Your utterance was not spoken: nobody can hear it.";
                break;
            }

            if (entry.text == "botsNoticeRefused") {
                line = "Your utterance was refused by the room's moderation "
                       "and was not spoken.";

                break;
            }

            continue;

        case bot_entry_kind::Reply: {
            flush_lines();

            engine::online::chat_message message;
            message.role = "assistant";
            message.content = entry.text;
            bot.messages.push_back(std::move(message));

            continue;
        }

        default:
            continue;
        }

        if (line.empty()) {
            continue;
        }

        if (!lines.empty()) {
            lines += '\n';
        }

        lines += line;
    }

    flush_lines();

    bot.folded_ordinal = bot.next_ordinal - 1;

    bot_trim_context(bot);
}

void bot_cap_unfolded(server_bot &bot) {
    std::size_t unfolded = bot.context.size();

    while (unfolded > 0 &&
           bot.context.at(unfolded - 1).ordinal > bot.folded_ordinal) {
        --unfolded;
    }

    std::size_t bytes = std::accumulate(
        bot.context.begin() + static_cast<std::ptrdiff_t>(unfolded),
        bot.context.end(), std::size_t{0},
        [](std::size_t total, const bot_context_entry &entry) {
            return total + bot_entry_bytes(entry);
        });

    if (bytes <= bot_unfolded_bytes) {
        return;
    }

    /** A fold only ever appends plain messages, so it must not land between an
        assistant message carrying tool calls and the tool results answering it,
       nor restate a reply whose traffic is still arriving: an oversized tail in
       the middle of one round waits for the finish that closes the round. */
    if (!bot.context.empty()) {
        const bot_entry_kind tail = bot.context.back().kind;

        if (tail == bot_entry_kind::ToolCall ||
            tail == bot_entry_kind::ToolResult ||
            tail == bot_entry_kind::Reply) {
            return;
        }
    }

    /** A line the model has not read yet is never dropped, because the room's
       copy of it would be the only place it existed: the tail is folded into
       the transcript instead, which keeps it inside the conversation the next
       call sends and lets the compression over the 100K threshold summarize it
       later. The fold that follows then trims only entries the transcript
       already holds. */
    bot_fold_entries(bot);
}
} // namespace manotete::game::net
