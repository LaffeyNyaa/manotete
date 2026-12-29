#ifndef MANO_GAME_SCRIPT_PACKAGE_TREE_TYPES_H
#define MANO_GAME_SCRIPT_PACKAGE_TREE_TYPES_H

#include <stddef.h>

/// The folder a package is packed from and the relative prefix its entries
/// carry, bundled so a swapped pair cannot compile.
typedef struct mano_package_tree_walk {
    const char *directory;
    size_t directory_size;
    const char *base;
    size_t base_size;
} mano_package_tree_walk_t;

/// Owned relative paths; release each entry and `items` with `free`.
typedef struct mano_string_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_string_list_t;

/// Releases every owned path of `list` and its block; NULL is a no-op.
void mano_string_list_destroy(mano_string_list_t *list);

#endif // MANO_GAME_SCRIPT_PACKAGE_TREE_TYPES_H
