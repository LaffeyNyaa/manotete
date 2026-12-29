#ifndef MANO_GAME_PLAY_RULES_TYPES_H
#define MANO_GAME_PLAY_RULES_TYPES_H

#include <stddef.h>

/// Where a group of standing sprites places its `slot`-th member. A struct so
/// a caller can never hand the slot count where the slot is meant.
typedef struct mano_play_standing_layout {
    size_t members;
    size_t slot;
} mano_play_standing_layout_t;

/// How a stored script position stands among `members` actors. A struct so the
/// member count and the stored position never trade places.
typedef struct mano_play_actor_placement {
    size_t members;
    int position;
} mano_play_actor_placement_t;

#endif // MANO_GAME_PLAY_RULES_TYPES_H
