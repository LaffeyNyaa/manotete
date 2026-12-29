#ifndef MANO_GAME_NET_MODERATION_TYPES_H
#define MANO_GAME_NET_MODERATION_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/// Category of text the host's chat moderation refused.
typedef enum mano_moderation_category {
    MANO_MODERATION_NONE = 0,
    MANO_MODERATION_PROHIBITED_WORD,
    MANO_MODERATION_LINK,
    MANO_MODERATION_ADVERTISEMENT,
} mano_moderation_category_t;

/// Outcome of one chat moderation review.
typedef struct mano_moderation_result {
    bool blocked;
    mano_moderation_category_t category;
} mano_moderation_result_t;

#endif // MANO_GAME_NET_MODERATION_TYPES_H
