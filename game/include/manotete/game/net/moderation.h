#ifndef MANO_GAME_NET_MODERATION_H
#define MANO_GAME_NET_MODERATION_H

#include <stddef.h>

#include "manotete/game/net/moderation_types.h"

/// Reviews one host-authoritative chat utterance. Clients run no moderation
/// logic; the host logs the blocked category and refuses the utterance.
/// @param text Borrowed UTF-8 text.
/// @param size Byte count of `text`.
/// @return Whether the text was blocked and the reason category.
mano_moderation_result_t mano_moderation_review_chat(const char *text,
                                                     size_t size);

#endif // MANO_GAME_NET_MODERATION_H
