#ifndef MANO_TOOLS_FORMAT_OUTCOME_H
#define MANO_TOOLS_FORMAT_OUTCOME_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/tools/format/outcome_types.h"
#include "manotete/tools/format/status.h"
#include "manotete/tools/format/targets_types.h"

/// Collected report entries of one format run; opaque handle owning the
/// messages. Entries may be pushed from several threads under an external
/// lock, then read from one thread.
typedef struct mano_outcome_list mano_outcome_list_t;

/// Create an empty list; NULL when allocation failed.
mano_outcome_list_t *mano_outcome_list_create(void);

/// Destroy the list and every message it owns.
void mano_outcome_list_destroy(mano_outcome_list_t *list);

/// Record a batch-phase failure keyed (phase, group, batch, file, seq);
/// takes ownership of ``message`` (may be NULL) even when returning an error.
mano_status_t mano_outcome_push_failure(mano_outcome_list_t *list,
                                        long long phase, long long group,
                                        long long batch, long long file,
                                        size_t text_index, char *message);

/// Record a final-pass failure keyed (2, 0, 0, text_index); the message is
/// copied.
mano_status_t mano_outcome_push_final_failure(mano_outcome_list_t *list,
                                              size_t text_index,
                                              const char *message);

/// Number of recorded failures.
size_t mano_outcome_list_failed_count(const mano_outcome_list_t *list);

/// Print the report: failure messages to stderr in key order, then the
/// ``[formatted]`` and ``[failed]`` listings and the counters.
void mano_outcome_report(const char *root, mano_outcome_list_t *list,
                         const mano_targets_t *targets, const bool *changed,
                         const mano_counts_t *counts);

/// Short human description of a status for failure messages.
const char *mano_outcome_describe_status(mano_status_t status);

/// Copy of ``text`` without leading and trailing whitespace; owned by the
/// caller and NULL when the result is empty.
char *mano_outcome_strip_copy(const char *text);

/// ``head`` and ``tail`` joined by one newline; owned by the caller.
char *mano_outcome_join_lines(const char *head, const char *tail);

#endif // MANO_TOOLS_FORMAT_OUTCOME_H
