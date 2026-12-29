#ifndef MANO_GAME_NET_SESSION_BOTS_H
#define MANO_GAME_NET_SESSION_BOTS_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// Handles a `MANO_MSG_BOT_LIST` from the server.
void mano_session_bot_apply_list(mano_session_t *session, const void *data,
                                 size_t size);

/// Handles a `MANO_MSG_BOT_STATE` from the server.
void mano_session_bot_apply_state(mano_session_t *session, const void *data,
                                  size_t size);

/// Handles a `MANO_MSG_BOT_ENTRY` from the server.
void mano_session_bot_apply_entry(mano_session_t *session, const void *data,
                                  size_t size);

/// Handles a `MANO_MSG_BOT_RESULT` from the server.
void mano_session_bot_apply_result(mano_session_t *session, const void *data,
                                   size_t size);

/// Offers the local character chosen for a bot add when the room has no role
/// list of its own.
void mano_session_bot_offer_character(mano_session_t *session);

/// Drains bot info and conversation entries into the admin window's lists.
void mano_session_bot_pump(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_BOTS_H
