#include "manotete/game/net/bot_context_trim.h"

#include <cstddef>
#include <numeric>
#include <string>
#include <vector>

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"

namespace manotete::game::net::detail {
[[nodiscard]] std::size_t
bot_context_trim::entry_bytes(const bot_context_entry &entry) {
    return sizeof(bot_context_entry) + entry.speaker.size() + entry.text.size();
}

void bot_context_trim::trim(server_bot &bot) {
    std::size_t bytes =
        std::accumulate(bot.context.begin(), bot.context.end(), std::size_t{0},
                        [](std::size_t total, const bot_context_entry &entry) {
                            return total + bot_context_trim::entry_bytes(entry);
                        });

    std::size_t first = 0;

    while (bytes > bot_context_bytes && first < bot.context.size() &&
           bot.context.at(first).ordinal <= bot.folded_ordinal) {
        bytes -= bot_context_trim::entry_bytes(bot.context.at(first));
        ++first;
    }

    if (first == 0) {
        return;
    }

    bot.context.erase(bot.context.begin(),
                      bot.context.begin() + static_cast<std::ptrdiff_t>(first));
}
} // namespace manotete::game::net::detail
