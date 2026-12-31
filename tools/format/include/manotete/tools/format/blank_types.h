#ifndef MANO_TOOLS_FORMAT_BLANK_TYPES_H
#define MANO_TOOLS_FORMAT_BLANK_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/tools/format/status.h"

/// Which block edge a line opens or closes.
typedef enum mano_blank_kind_t {
    MANO_BLANK_KIND_NONE = 0,
    MANO_BLANK_KIND_STATEMENT,
    MANO_BLANK_KIND_DEFINITION
} mano_blank_kind_t;

/// An inclusive line range.
typedef struct mano_blank_range_t {
    size_t first;
    size_t last;
} mano_blank_range_t;

/// A brace pair span; ``function`` marks a body holding statements.
typedef struct mano_blank_pair_t {
    size_t open;
    size_t close;
    bool function;
} mano_blank_pair_t;

/// A statement span with its attached comment group and shape.
typedef struct mano_blank_unit_t {
    size_t start;
    size_t end;
    size_t head;
    bool doc;
    bool definition;
} mano_blank_unit_t;

/// One source file split into lines with the lexical facts the pass needs.
/// All arrays are parallel to ``lines`` and owned together.
typedef struct mano_blank_state_t {
    char **lines;
    char **codes;
    size_t line_count;
    bool *zone;
    bool *frozen;
    bool *open_ends;
    bool *literal;
    const char *const *doc_prefixes;
    size_t doc_prefix_count;
} mano_blank_state_t;

/// Which line edges open or close a block, plus the body-shape facts.
typedef struct mano_blank_blocks_t {
    unsigned char *opens;
    unsigned char *closes;
    bool *continuations;
    bool *wraps;
    bool *expr_edges;
    mano_blank_pair_t *pairs;
    size_t pair_count;
    size_t pair_capacity;
    mano_blank_range_t *tight;
    size_t tight_count;
    size_t tight_capacity;
    mano_blank_range_t *braces;
    size_t braces_count;
    size_t braces_capacity;
} mano_blank_blocks_t;

/// One line's masking output, grown as the masker walks the written line.
typedef struct mano_blank_line_buffer_t {
    char *data;
    size_t size;
    size_t capacity;
} mano_blank_line_buffer_t;

/// The language-specific hooks the shared blank-line planner runs on.
typedef struct mano_blank_rules_t {
    mano_status_t (*read)(const char *text, mano_blank_state_t *state);

    mano_status_t (*units)(const mano_blank_state_t *state,
                           mano_blank_unit_t **units, size_t *unit_count,
                           mano_blank_blocks_t *blocks);

    bool (*top)(const mano_blank_state_t *state,
                const mano_blank_blocks_t *blocks, size_t index);

    bool (*tail)(const mano_blank_state_t *state,
                 const mano_blank_blocks_t *blocks, size_t index);

    bool (*open_edge)(const mano_blank_state_t *state,
                      const mano_blank_blocks_t *blocks, size_t index);

    bool (*close_edge)(const mano_blank_state_t *state,
                       const mano_blank_blocks_t *blocks, size_t index);

    bool (*list_gap)(const mano_blank_state_t *state,
                     const mano_blank_blocks_t *blocks, size_t previous,
                     size_t following);

    bool (*row_gap)(const mano_blank_state_t *state,
                    const mano_blank_blocks_t *blocks, size_t previous,
                    size_t following);

    mano_status_t (*flat_bodies)(const mano_blank_state_t *state,
                                 const mano_blank_unit_t *units,
                                 size_t unit_count,
                                 const mano_blank_blocks_t *blocks,
                                 const bool *inserts,
                                 mano_blank_range_t **out_flat,
                                 size_t *out_flat_count);
} mano_blank_rules_t;

#endif // MANO_TOOLS_FORMAT_BLANK_TYPES_H
