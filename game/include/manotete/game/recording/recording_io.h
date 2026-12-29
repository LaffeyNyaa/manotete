#ifndef MANO_GAME_RECORDING_RECORDING_IO_H
#define MANO_GAME_RECORDING_RECORDING_IO_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/recording_text_types.h"

/// Fills `*error` with the localized text of `key`; returns false so callers
/// can return it directly.
bool mano_recording_io_fail(char **error, const char *key, size_t key_size);

/// Reads a journal or definition log as lines, replacing `out`.
/// @return True when the file could be opened; false when it is missing or
/// unreadable.
bool mano_recording_io_read_lines(const char *path, size_t path_size,
                                  mano_recording_text_list_t *out);

/// Index of the last non-empty line, or `count` when the file is blank; a torn
/// final line left by a crash is skipped instead of rejecting the whole file.
size_t
mano_recording_io_last_content_line(const mano_recording_text_list_t *lines);

/// Appends encoded log lines as-is, replacing the file atomically so a failed
/// write cannot leave a torn line in the middle.
bool mano_recording_io_append_lines(const char *path, size_t path_size,
                                    const mano_recording_text_list_t *lines);

/// Appends one encoded log line.
bool mano_recording_io_append_line(const char *path, size_t path_size,
                                   const char *line, size_t line_size);

#endif // MANO_GAME_RECORDING_RECORDING_IO_H
