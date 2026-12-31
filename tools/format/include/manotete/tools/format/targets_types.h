#ifndef MANO_TOOLS_FORMAT_TARGETS_TYPES_H
#define MANO_TOOLS_FORMAT_TARGETS_TYPES_H

#include <stddef.h>

/// The formatter group a file belongs to; ``MANO_GROUP_NONE`` files still take
/// part in the final newline pass.
typedef enum mano_format_group_t {
    MANO_GROUP_NONE = 0,
    MANO_GROUP_CLANG,
    MANO_GROUP_SHADER,
    MANO_GROUP_CMAKE,
    MANO_GROUP_PRETTIER_JSON,
    MANO_GROUP_PRETTIER_MARKDOWN,
    MANO_GROUP_PRETTIER_YAML,
    MANO_GROUP_COUNT
} mano_format_group_t;

/// One walk-readable text file with the snapshot taken during the walk.
typedef struct mano_text_file_t {
    char *path;
    char *data;
    size_t size;
    mano_format_group_t group;
} mano_text_file_t;

/// Indexes into ``mano_targets_t.text_files`` for one formatter group.
typedef struct mano_group_list_t {
    size_t *items;
    size_t count;
    size_t capacity;
} mano_group_list_t;

/// Every format target collected from one walk of the repository root.
typedef struct mano_targets_t {
    mano_text_file_t *text_files;
    size_t text_count;
    size_t text_capacity;
    mano_group_list_t groups[MANO_GROUP_COUNT];
    size_t skipped;
} mano_targets_t;

#endif // MANO_TOOLS_FORMAT_TARGETS_TYPES_H
