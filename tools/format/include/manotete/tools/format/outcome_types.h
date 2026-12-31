#ifndef MANO_TOOLS_FORMAT_OUTCOME_TYPES_H
#define MANO_TOOLS_FORMAT_OUTCOME_TYPES_H

#include <stddef.h>

/// Aggregated counters of one format run, reported at the end.
typedef struct mano_counts_t {
    size_t skipped;
    size_t formatted;
    size_t unchanged;
    size_t failed;
    size_t newline;
} mano_counts_t;

#endif // MANO_TOOLS_FORMAT_OUTCOME_TYPES_H
