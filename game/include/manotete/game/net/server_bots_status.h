#ifndef MANO_GAME_NET_SERVER_BOTS_STATUS_H
#define MANO_GAME_NET_SERVER_BOTS_STATUS_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_state.h"

/// Sends one bot entry to every logged-in admin holding a room slot.
void mano_server_bot_send_entry(mano_server_state_t *state,
                                const mano_message_bot_entry_t *message);

/// Announces one bot's current status to every logged-in admin.
void mano_server_bot_announce(mano_server_state_t *state,
                              const mano_server_bot_t *bot);

/// Appends one context entry to `bot`, caps its unfolded tail and reports it.
void mano_server_bot_push_entry(mano_server_state_t *state,
                                mano_server_bot_t *bot, uint8_t kind,
                                const char *speaker, size_t speaker_size,
                                const char *text, size_t text_size);

/// Sends the whole bot list to `to_peer`.
void mano_server_bot_announce_list(mano_server_state_t *state,
                                   uint32_t to_peer);

/// Sends up to `request->count` history entries before `before_ordinal`.
void mano_server_bot_send_history(mano_server_state_t *state, uint32_t to_peer,
                                  const mano_message_bot_request_t *request);

#endif // MANO_GAME_NET_SERVER_BOTS_STATUS_H
