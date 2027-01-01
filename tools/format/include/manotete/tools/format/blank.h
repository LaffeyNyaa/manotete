#ifndef MANO_TOOLS_FORMAT_BLANK_H
#define MANO_TOOLS_FORMAT_BLANK_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/tools/format/blank_types.h"
#include "manotete/tools/format/status.h"

/// Add the blank lines around multi-line statements and drop the block-edge
/// ones; the result is a NUL-terminated string owned by the caller.
mano_status_t mano_blank_apply(const char *text,
                               const mano_blank_rules_t *rules,
                               char **out_text);

/// Release the state's owned arrays and reset it.
void mano_blank_state_release(mano_blank_state_t *state);

/// Release the blocks' owned arrays and reset it.
void mano_blank_blocks_release(mano_blank_blocks_t *blocks);

/// Return the length of the leading identifier of ``code`` (after spaces); the
/// start of the word is returned through ``word``. Returns 0 when there is
/// none.
size_t mano_blank_identifier(const char *code, const char **word);

/// Return true when the leading identifier of ``code`` equals one of ``words``.
bool mano_blank_identifier_in(const char *code, const char *const *words,
                              size_t count);

/// Return how much the bracket nesting of one masked line changes.
int mano_blank_bracket_change(const char *code);

/// Blank the masked line up to and including ``end``; returns the new position
/// and reports through ``closed`` whether the terminator came on this line.
size_t mano_blank_mask_until(mano_blank_line_buffer_t *buffer, const char *line,
                             size_t index, const char *end, bool *closed);

/// Blank a quoted string; returns the new position and reports ``closed``.
size_t mano_blank_mask_quoted(mano_blank_line_buffer_t *buffer,
                              const char *line, size_t index, char quote,
                              bool *closed);

void mano_blank_buffer_push(mano_blank_line_buffer_t *buffer, char ch);

void mano_blank_buffer_push_spaces(mano_blank_line_buffer_t *buffer,
                                   size_t count);

/// NUL-terminate the buffer (an empty one becomes "") and hand the string off.
char *mano_blank_buffer_finish(mano_blank_line_buffer_t *buffer);

/// Collect the line indexes wrapped by ``clang-format off`` regions into
/// ``zone``.
void mano_blank_format_off_zones(char *const *lines, size_t count, bool *zone);

/// Collect the continuation lines of ``#define`` directives into ``frozen`` and
/// ``open_ends``.
void mano_blank_frozen_directives(char *const *codes, size_t count,
                                  bool *frozen, bool *open_ends);

/// Attach the leading comment group to a statement span; a negative
/// ``definition`` means the shape is detected from the code.
mano_blank_unit_t mano_blank_build_unit(const mano_blank_state_t *state,
                                        size_t start, size_t end,
                                        int definition);

/// Default block hooks for languages whose units carry block edges directly.
bool mano_blank_block_top(const mano_blank_state_t *state,
                          const mano_blank_blocks_t *blocks, size_t index);

bool mano_blank_block_tail(const mano_blank_state_t *state,
                           const mano_blank_blocks_t *blocks, size_t index);

bool mano_blank_block_open_edge(const mano_blank_state_t *state,
                                const mano_blank_blocks_t *blocks,
                                size_t index);

bool mano_blank_block_close_edge(const mano_blank_state_t *state,
                                 const mano_blank_blocks_t *blocks,
                                 size_t index);

#endif // MANO_TOOLS_FORMAT_BLANK_H
