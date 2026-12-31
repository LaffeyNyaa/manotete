#ifndef MANO_TOOLS_FORMAT_TEXT_H
#define MANO_TOOLS_FORMAT_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/tools/format/status.h"

/// A fallible text result; ``text`` is NUL-terminated and owned by the caller.
typedef struct mano_text_result_t {
    mano_status_t status;
    char *text;
} mano_text_result_t;

/// Return True when ``data`` is well-formed UTF-8 with no surrogates or
/// overlongs.
bool mano_text_valid_utf8(const char *data, size_t size);

/// Read ``path`` as text; ``max_bytes`` of 0 means unlimited. ``result->text``
/// is owned by the caller and NULL unless the status is ``MANO_OK``.
mano_status_t mano_text_read_file(const char *path, size_t max_bytes,
                                  mano_text_result_t *result);

/// Write ``data`` (NUL-terminated) to ``path`` as bytes.
mano_status_t mano_text_write_file(const char *path, const char *data);

/// Return ``data`` rewritten to end with exactly one dominant terminator; owned
/// by the caller.
char *mano_text_fix_final_newline(const char *data);

/// Split ``text`` on line feeds into owned NUL-terminated lines; owned by the
/// caller.
mano_status_t mano_text_split_lines(const char *text, char ***out_lines,
                                    size_t *out_count);

#endif // MANO_TOOLS_FORMAT_TEXT_H
