#include "manotete/game/net/bot_reply_transcript.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/server_bot_ops.h"

namespace manotete::game::net::detail {
void bot_reply_transcript::record_usage(
    server_bot &bot, const engine::online::chat_usage &usage) {
    bot.context_tokens =
        usage.prompt_tokens != 0 ? usage.prompt_tokens : usage.total_tokens;

    bot.cache_permille =
        usage.has_cached_tokens
            ? static_cast<std::uint32_t>(
                  static_cast<std::uint64_t>(usage.cached_tokens) * 1000U /
                  std::max<std::uint32_t>(usage.prompt_tokens, 1U))
            : 0U;
}

void bot_reply_transcript::release_call_result(bot_call_result &result) {
    std::string{}.swap(result.result.content);
    std::string{}.swap(result.result.reasoning);
    std::string{}.swap(result.result.finish_reason);

    std::vector<engine::online::chat_tool_call>{}.swap(
        result.result.tool_calls);

    std::string{}.swap(result.error);
}

std::size_t bot_reply_transcript::open_reply(server_bot &bot,
                                             const bot_call_result &result,
                                             std::string_view reply_text) {
    server_bot_ops::bot_fold_entries(bot);

    const std::size_t assistant_index = bot.messages.size();

    engine::online::chat_message assistant;
    assistant.role = "assistant";
    assistant.content = reply_text;
    assistant.tool_calls = result.result.tool_calls;

    bot.messages.push_back(std::move(assistant));

    return assistant_index;
}

void bot_reply_transcript::drop_refused_reply(server_bot &bot,
                                              std::size_t assistant_index) {
    if (bot.messages.at(assistant_index).tool_calls.empty()) {
        bot.messages.erase(bot.messages.begin() +
                           static_cast<long>(assistant_index));
    } else {
        bot.messages.at(assistant_index).content.clear();
    }

    if (!bot.context.empty() &&
        bot.context.back().kind == bot_entry_kind::Reply) {
        bot.context.pop_back();
    }
}

void bot_reply_transcript::note_compression_failure(server_bot &bot) {
    ++bot.compression_failures;

    if (bot.compression_failures < 2) {
        return;
    }

    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    bot.messages.clear();
    bot.messages.push_back(std::move(system));

    // The watermark stays where the last fold left it: the lines the bot
    // experienced while the compression call ran are still unfolded, and
    // the next fold must hand them to the rebuilt transcript instead of
    // skipping them.
    bot.context_tokens = 0;

    bot.compression_failures = 0;

    engine::core::log_warning(engine::i18n::key::logBotsContextDiscarded,
                              bot.character_name);
}
} // namespace manotete::game::net::detail
