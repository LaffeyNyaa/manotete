#ifndef MANO_ENGINE_PLATFORM_FILE_API_ADAPTER_H
#define MANO_ENGINE_PLATFORM_FILE_API_ADAPTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io_types.h"

/// Visits one directory entry by name; returning false stops the scan.
typedef bool (*mano_file_api_entry_visitor_t)(const char *name,
                                              size_t name_size,
                                              bool is_directory, void *user);

/// Opens `path` for binary reading as an SDL stream. The path is UTF-8 on
/// every platform.
/// @return The stream, or NULL with `errno` describing the failure; the caller
/// closes it with `mano_file_api_close`.
SDL_IOStream *mano_file_api_open_input(const char *path, size_t path_size);

/// Opens `path` for binary writing, truncating it; the parent directory must
/// exist.
/// @return The stream, or NULL with `errno` describing the failure.
SDL_IOStream *mano_file_api_open_output(const char *path, size_t path_size);

/// Closes `stream`, flushing it; NULL is a no-op.
/// @return OK, or ERR_IO when the stream cannot close or flush.
mano_status_t mano_file_api_close(SDL_IOStream *stream);

/// Moves `stream` to the absolute byte `offset`.
/// @return OK, ERR_RANGE when the offset exceeds the platform range, or
/// ERR_IO when the move fails.
mano_status_t mano_file_api_seek(SDL_IOStream *stream, uint64_t offset);

/// Inspects `path`, following a final symbolic link as every reader does.
/// @param out Receives the kind and, for a file, its size and modification
/// time in seconds since the Unix epoch; a missing path yields
/// `MANO_FILE_KIND_MISSING`.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_file_api_info(const char *path, size_t path_size,
                                 mano_file_info_t *out);

/// Creates or truncates `path` and writes all of `data`; a Windows junction or
/// other reparse point at `path` is refused so a write never follows a link out
/// of the directory the game chose.
/// @return OK, ERR_INVALID for a link target, or ERR_IO with `errno` set.
mano_status_t mano_file_api_write(const char *path, size_t path_size,
                                  const uint8_t *data, size_t data_size);

/// Removes the file or the empty directory at `path`.
/// @return OK, ERR_NOT_FOUND when nothing is there, or ERR_IO with `errno` set.
mano_status_t mano_file_api_remove(const char *path, size_t path_size);

/// Creates the single directory `path`; a missing parent is reported, not
/// created.
/// @return OK, ERR_STATE when the directory already exists, or ERR_IO with
/// `errno` set.
mano_status_t mano_file_api_make_directory(const char *path, size_t path_size);

/// Renames `source` to `destination`, replacing an existing file there.
/// @return OK or ERR_IO with `errno` set.
mano_status_t mano_file_api_rename(const char *source, size_t source_size,
                                   const char *destination,
                                   size_t destination_size);

/// @return True when `path` itself is a Windows junction or other reparse
/// point, which a write would otherwise follow; outside Windows a symbolic
/// link cannot be told from its target through SDL, so the write is attempted
/// and its own failure is reported.
bool mano_file_api_is_link(const char *path, size_t path_size);

/// Enumerates the entries directly inside `directory`, skipping `.` and `..`.
/// @param visitor Called once per entry until it returns false.
/// @return OK, ERR_NOT_FOUND when the directory cannot be opened, or ERR_IO
/// with `errno` set.
mano_status_t mano_file_api_enumerate(const char *directory,
                                      size_t directory_size,
                                      mano_file_api_entry_visitor_t visitor,
                                      void *user);

/// @return True when both byte ranges match without ASCII case.
bool mano_file_api_equals_ignore_case(const char *left, size_t left_size,
                                      const char *right, size_t right_size);

#endif // MANO_ENGINE_PLATFORM_FILE_API_ADAPTER_H
