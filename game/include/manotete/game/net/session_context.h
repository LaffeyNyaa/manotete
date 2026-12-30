#ifndef MANO_GAME_NET_SESSION_CONTEXT_H
#define MANO_GAME_NET_SESSION_CONTEXT_H

#include "manotete/game/net/session_context_types.h"

/// Initializes `context` to an empty session data block.
void mano_session_context_init(mano_session_context_t *context);

/// Releases every owned text, list and nested resource in `context`.
void mano_session_context_destroy(mano_session_context_t *context);

#endif // MANO_GAME_NET_SESSION_CONTEXT_H
