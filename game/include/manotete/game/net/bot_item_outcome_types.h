#ifndef MANO_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H
#define MANO_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// One presence an item action may name as its receiver, paired with the id it
/// resolves to. `name` is borrowed for the call.
typedef struct mano_bot_item_target {
    const char *name;
    size_t name_size;
    uint32_t id;
} mano_bot_item_target_t;

typedef struct mano_bot_item_target_list {
    mano_bot_item_target_t *items;
    size_t count;
    size_t capacity;
} mano_bot_item_target_list_t;

/// Releases a target list block (not the borrowed names).
void mano_bot_item_target_list_destroy(mano_bot_item_target_list_t *list);

#endif // MANO_GAME_NET_BOT_ITEM_OUTCOME_TYPES_H
