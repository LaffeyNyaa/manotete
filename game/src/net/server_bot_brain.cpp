#include <cstdint>
#include <memory>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_internal.h"

namespace manotete::game::net {
void bot_brain_prepare(server_bot &bot) {
    if (bot.chat == nullptr) {
        bot.chat = std::make_shared<engine::online::chat_client>();
    }

    engine::online::chat_message system;
    system.role = "system";

    system.content = bot_system_prompt(bot.character_name, bot.persona,
                                       bot.character.gender, bot.background);

    bot.messages.clear();
    bot.messages.push_back(std::move(system));

    /** Entries fed before the persona arrived, such as a held role's history,
        stay unfolded so the first update replays them after the fresh system
        prompt. */
    bot.folded_ordinal = 0;

    /** A fresh brain has called nobody yet, so the admin window reports an
        empty context, no cache share and no compression debt. */
    bot.context_tokens = 0;

    bot.cache_permille = 0;
    bot.compression_failures = 0;

    bot.pending.reset();
    bot.call_running = false;
    bot.next_call_ticks = SDL_GetTicks() + bot_call_interval_ms;

    /** A fresh brain, whether it entered for the first time or took over a
        role, owns no audio from before it existed. */
    bot_reset_voice_wait(bot);
}

void bot_brain_update(server_state &state, server_bot &bot) {
    const std::uint64_t now = SDL_GetTicks();

    /** A playback hides the room's own dialogue, so a bot neither starts a call
        nor speaks: a call already running still finishes, and its result is
        dropped instead of published, because it answered a world the script
        has replaced. The lines the playback appends stay in its context. */
    if (state.script_playback.active) {
        bot_discard_pending_call(state, bot);
        return;
    }

    bot_collect_call(state, bot, now);

    if (!bot.call_running && bot.status == bot_status::Joined &&
        state.bot_tasks != nullptr && now >= bot.next_call_ticks &&
        bot.voice_wait_count == 0) {
        /** A context the last call already reported as over the window must be
            summarized before it is sent again, because an ordinary call would
            hand the provider an oversized prompt it can only reject. */
        bot_start_call(state, bot,
                       bot_context_needs_compression(bot.context_tokens), now);
    }
}

void bot_resume_script(server_state &state) {
    const std::uint64_t now = SDL_GetTicks();

    for (server_bot &bot : state.bots) {
        bot.next_call_ticks = now + bot_call_interval_ms;
    }
}

void bot_brain_detach(server_bot &bot) {
    bot.pending.reset();
    bot.chat.reset();
    bot.messages.clear();
    bot.call_running = false;
}
} // namespace manotete::game::net
