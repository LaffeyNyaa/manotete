#include "manotete/game/net/bot_voice_wait_queue.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <SDL3/SDL.h>

#include "manotete/game/net/trigger_jitter_source.h"

namespace manotete::game::net::detail {
void bot_voice_wait_queue::schedule_call(server_bot &bot,
                                         std::uint64_t trigger_at) {
    if (bot.next_call_ticks == 0) {
        bot.next_call_ticks = trigger_at;
        return;
    }

    bot.next_call_ticks = std::min(bot.next_call_ticks, trigger_at);
}

[[nodiscard]] bot_voice_wait &bot_voice_wait_queue::slot(server_bot &bot,
                                                         std::size_t ordinal) {
    return bot.voice_waits.at((bot.voice_wait_head + ordinal) %
                              bot_voice_wait_limit);
}

void bot_voice_wait_queue::push(server_bot &bot, const bot_voice_wait &wait,
                                std::uint64_t cooldown_end) {
    if (wait.utterance == 0) {
        const std::uint64_t now = SDL_GetTicks();

        const std::uint64_t remaining =
            cooldown_end > now ? cooldown_end - now : 0;

        schedule_call(bot, now + remaining +
                               trigger_jitter_source::instance().draw());

        return;
    }

    if (bot.voice_wait_count >= bot_voice_wait_limit) {
        bot.voice_wait_head = (bot.voice_wait_head + 1U) % bot_voice_wait_limit;
        --bot.voice_wait_count;
    }

    slot(bot, bot.voice_wait_count++) = wait;
}
} // namespace manotete::game::net::detail
