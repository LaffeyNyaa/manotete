#ifndef MANO_GAME_NET_NET_COLLECTIONS_H
#define MANO_GAME_NET_NET_COLLECTIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_wire_types.h"

/// Shared plain C helpers for net state: owned strings and per-use
/// `{ items, count, capacity }` lists. Every list owns its `items` block and
/// frees it with `free`; counted strings in a list are freed individually
/// before the list itself is released.

/// @return OK and a malloc'ed NUL-terminated copy of `text`, or ERR_ALLOC.
char *mano_net_str_dup(const char *text, size_t size);

/// Frees `*slot` and sets it to NULL.
void mano_net_str_clear(char **slot);

/// Replaces `*slot` with a duplicate of `text`; the old value is freed.
/// @return OK, or ERR_ALLOC leaving the old value intact.
mano_status_t mano_net_str_set(char **slot, const char *text, size_t size);

/// Frees each of the `count` strings in `items` and then `items` itself.
void mano_net_str_list_destroy(char **items, size_t count);

/// @return OK and a malloc'ed zero-initialized `count * size` block, or
/// ERR_ALLOC / ERR_INVALID on overflow.
mano_status_t mano_net_block_alloc(size_t count, size_t size, void **out);

/// Appends `size` bytes from `data` to `list`, growing it geometrically.
/// @return OK, or ERR_ALLOC / ERR_INVALID.
mano_status_t mano_net_byte_list_append(mano_byte_list_t *list,
                                        const void *data, size_t size);

/// @return True when `value` occurs in the counted `uint32_t` list.
bool mano_net_u32_list_contains(const uint32_t *items, size_t count,
                                uint32_t value);

/// @return The index of `value` in the counted `uint32_t` list, or `count`.
size_t mano_net_u32_list_index_of(const uint32_t *items, size_t count,
                                  uint32_t value);

/// Ensures `list` holds at least `needed` elements.
#define MANO_NET_LIST_RESERVE(list, needed)                                    \
    do {                                                                       \
        size_t needed_count = (needed);                                        \
        if (needed_count > (list)->capacity) {                                 \
            size_t next_capacity =                                             \
                (list)->capacity == 0U ? 8U : (list)->capacity;                \
            while (next_capacity < needed_count) {                             \
                next_capacity *= 2U;                                           \
            }                                                                  \
            void *grown = realloc((list)->items,                               \
                                  next_capacity * sizeof(*(list)->items));     \
            if (grown != NULL) {                                               \
                (list)->items = grown;                                         \
                (list)->capacity = next_capacity;                              \
            }                                                                  \
        }                                                                      \
    } while (0)

/// Appends `value` to `list` when capacity allows a geometric growth.
#define MANO_NET_LIST_PUSH(list, value)                                        \
    do {                                                                       \
        if ((list)->count == (list)->capacity) {                               \
            size_t next_capacity =                                             \
                (list)->capacity == 0U ? 8U : (list)->capacity * 2U;           \
            void *grown = realloc((list)->items,                               \
                                  next_capacity * sizeof(*(list)->items));     \
            if (grown != NULL) {                                               \
                (list)->items = grown;                                         \
                (list)->capacity = next_capacity;                              \
            }                                                                  \
        }                                                                      \
        if ((list)->count < (list)->capacity) {                                \
            (list)->items[(list)->count++] = (value);                          \
        }                                                                      \
    } while (0)

/// Removes the element at `index`, shifting the tail down, and returns nothing.
#define MANO_NET_LIST_REMOVE_AT(list, index)                                   \
    do {                                                                       \
        size_t remove_at = (index);                                            \
        if (remove_at < (list)->count) {                                       \
            for (size_t move_at = remove_at + 1U; move_at < (list)->count;     \
                 ++move_at) {                                                  \
                (list)->items[move_at - 1U] = (list)->items[move_at];          \
            }                                                                  \
            --(list)->count;                                                   \
        }                                                                      \
    } while (0)

/// Empties `list` without releasing its `items` block.
#define MANO_NET_LIST_RESET(list)                                              \
    do {                                                                       \
        (list)->count = 0U;                                                    \
    } while (0)

/// Frees `list->items` and empties `list`.
#define MANO_NET_LIST_DESTROY(list)                                            \
    do {                                                                       \
        free((list)->items);                                                   \
        (list)->items = NULL;                                                  \
        (list)->count = 0U;                                                    \
        (list)->capacity = 0U;                                                 \
    } while (0)

#endif // MANO_GAME_NET_NET_COLLECTIONS_H
