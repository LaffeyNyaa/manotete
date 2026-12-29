#ifndef MANO_GAME_NET_BOT_VOICE_WAIT_QUEUE_H
#define MANO_GAME_NET_BOT_VOICE_WAIT_QUEUE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots_types.h"

/// Moves `bot`'s next-call timer back to `trigger_at`, never pushing an
/// already earlier timer later.
void mano_bot_voice_schedule_call(mano_server_bot_t *bot, uint64_t trigger_at);

/// @return Borrowed ring slot `ordinal` from the queue head.
mano_bot_voice_wait_t *mano_bot_voice_wait_slot(mano_server_bot_t *bot,
                                                size_t ordinal);

/// Adds one wait, dropping the oldest when the ring is full; a wait naming no
/// utterance instead schedules the round after `cooldown_end`.
void mano_bot_voice_wait_push(mano_server_bot_t *bot,
                              const mano_bot_voice_wait_t *wait,
                              uint64_t cooldown_end);

#endif // MANO_GAME_NET_BOT_VOICE_WAIT_QUEUE_H
