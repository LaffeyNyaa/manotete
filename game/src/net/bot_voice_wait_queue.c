#include "manotete/game/net/bot_voice_wait_queue.h"

#include <SDL3/SDL.h>

#include "manotete/game/net/net_util.h"
#include "manotete/game/net/trigger_jitter_source.h"

void mano_bot_voice_schedule_call(mano_server_bot_t *bot, uint64_t trigger_at) {
    if (bot == NULL) {
        return;
    }

    if (bot->next_call_ticks == 0U || trigger_at < bot->next_call_ticks) {
        bot->next_call_ticks = trigger_at;
    }
}

mano_bot_voice_wait_t *mano_bot_voice_wait_slot(mano_server_bot_t *bot,
                                                size_t ordinal) {
    if (bot == NULL || ordinal >= MANO_BOT_VOICE_WAIT_LIMIT) {
        return NULL;
    }

    return &bot->voice_waits[(bot->voice_wait_head + ordinal) %
                             MANO_BOT_VOICE_WAIT_LIMIT];
}

void mano_bot_voice_wait_push(mano_server_bot_t *bot,
                              const mano_bot_voice_wait_t *wait,
                              uint64_t cooldown_end) {
    if (bot == NULL || wait == NULL) {
        return;
    }

    if (wait->utterance == 0U) {
        const uint64_t now = mano_net_ticks();
        const uint64_t remaining = cooldown_end > now ? cooldown_end - now : 0U;

        mano_bot_voice_schedule_call(bot, now + remaining +
                                              mano_trigger_jitter_draw(bot));

        return;
    }

    if (bot->voice_wait_count >= MANO_BOT_VOICE_WAIT_LIMIT) {
        bot->voice_wait_head =
            (bot->voice_wait_head + 1U) % MANO_BOT_VOICE_WAIT_LIMIT;

        --bot->voice_wait_count;
    }

    *mano_bot_voice_wait_slot(bot, bot->voice_wait_count) = *wait;
    ++bot->voice_wait_count;
}
