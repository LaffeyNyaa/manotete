#ifndef MANO_GAME_NET_BOT_PUBLISH_HASHER_H
#define MANO_GAME_NET_BOT_PUBLISH_HASHER_H

#include "manotete/game/net/server_types.h"

typedef mano_bot_publish_file_list_t mano_bot_publish_batch_t;

/// Hashes every file in `files` that exists and is within the offer bound,
/// setting `ok` and `size` on each; stops after a failed CharacterJson root.
void mano_bot_publish_hash(mano_bot_publish_file_list_t *files);

#endif // MANO_GAME_NET_BOT_PUBLISH_HASHER_H
