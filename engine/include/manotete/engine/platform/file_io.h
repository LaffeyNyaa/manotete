#ifndef MANO_ENGINE_PLATFORM_FILE_IO_H
#define MANO_ENGINE_PLATFORM_FILE_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io_types.h"

/// Probes one existing entry a scan found; returning false stops the scan.
/// `name` borrows the entry name and stays valid only for the call.
typedef bool (*mano_file_io_entry_visitor_t)(const char *name, size_t name_size,
                                             bool is_directory, void *user);

/// Records one failed change so the game can log it and open its error dialog.
/// The failure it reads is borrowed for the call only. Registering an
/// application handler replaces the default, which drops failures, so the
/// engine never depends on the game's UI.
/// @param handler May be NULL to drop failures again.
/// @param user Passed back unchanged to `handler`.
void mano_file_io_set_failure_handler(mano_file_failure_handler_t handler,
                                      void *user);

/// @return True for an Android content URI, which the stdio backend cannot
/// open; such a path must reach a platform bridge instead.
bool mano_file_io_is_content_uri(const char *path, size_t path_size);

/// @param out Receives the kind and, for a file, its size and modification
/// time in seconds since the Unix epoch; zeroed for a missing path.
/// @return OK with `out` filled (kind MISSING when nothing is there),
/// ERR_INVALID for a NULL `out`, or ERR_IO with `errno` set.
mano_status_t mano_file_io_info(const char *path, size_t path_size,
                                mano_file_info_t *out);

/// @param exists Receives true only for a regular file, never a directory.
/// @return OK, ERR_INVALID for a NULL `exists`, or ERR_IO with `errno` set.
mano_status_t mano_file_io_exists(const char *path, size_t path_size,
                                  bool *exists);

/// @param is_directory Receives true only for a directory.
/// @return OK, ERR_INVALID for a NULL out parameter, or ERR_IO with `errno`
/// set.
mano_status_t mano_file_io_is_directory(const char *path, size_t path_size,
                                        bool *is_directory);

/// @param size Receives the byte size of a regular file.
/// @return OK, ERR_INVALID for a NULL out parameter, or ERR_NOT_FOUND when
/// `path` is not a readable file.
mano_status_t mano_file_io_size(const char *path, size_t path_size,
                                uint64_t *size);

/// @param modified Receives seconds since the Unix epoch; meaningful only
/// compared with an earlier reading of the same path.
/// @return OK, ERR_INVALID for a NULL out parameter, or ERR_NOT_FOUND when
/// `path` is not a readable file.
mano_status_t mano_file_io_modified(const char *path, size_t path_size,
                                    int64_t *modified);

/// Lists the entries directly inside `directory` that match `pattern`, a shell
/// glob where `*` and `?` never cross a path separator and an empty pattern
/// matches every name; matching is case-sensitive and entries arrive in byte
/// order, so ids keep one order on every filesystem. A missing directory
/// visits nothing, because a library starts empty.
/// @param visitor Called once per matching entry until it returns false.
/// @return OK, ERR_INVALID for a NULL visitor, ERR_ALLOC when the scan cannot
/// collect its names, or ERR_IO with `errno` set.
mano_status_t mano_file_io_entries(const char *directory, size_t directory_size,
                                   const char *pattern, size_t pattern_size,
                                   mano_file_entry_filter_t filter,
                                   mano_file_io_entry_visitor_t visitor,
                                   void *user);

/// Reads the whole file.
/// @param path Borrowed path bytes.
/// @return OK and the owned bytes, which the caller frees (never NULL on OK,
/// an empty file yields a 1-byte block), ERR_INVALID for a NULL `path` with a
/// non-zero size, ERR_NOT_FOUND, ERR_ALLOC, or ERR_IO with `errno` set.
mano_bytes_result_t mano_file_io_read(const char *path, size_t path_size);

/// Reads at most `max_bytes` from the start of a file, so format sniffing
/// never loads a whole track.
/// @return OK and the owned bytes, which the caller frees, with the same
/// failure statuses as `read`.
mano_bytes_result_t mano_file_io_read_prefix(const char *path, size_t path_size,
                                             size_t max_bytes);

/// Reads exactly `out_size` bytes starting at `offset` into `out`.
/// @return OK, ERR_INVALID for a NULL `out` with a non-zero size or an empty
/// read, ERR_RANGE when the offset exceeds the platform range or the file ends
/// short, ERR_NOT_FOUND, or ERR_IO.
mano_status_t mano_file_io_read_range(const char *path, size_t path_size,
                                      uint64_t offset, uint8_t *out,
                                      size_t out_size);

/// Reads a whole file as text.
/// @return OK and the owned NUL-terminated text, which the caller frees, or
/// ERR_INVALID for a NULL `path` with a non-zero size, ERR_NOT_FOUND,
/// ERR_ALLOC, or ERR_IO.
mano_text_result_t mano_file_io_read_text(const char *path, size_t path_size);

/// Creates or truncates `path` and writes all of `data`. The parent directory
/// must exist. A symbolic link, junction or reparse point at `path` is refused
/// on Windows, so no write follows a link out of the directory the game chose.
/// @param data Borrowed bytes; may be NULL only when `data_size` is zero.
/// @return OK, ERR_INVALID for a link target, ERR_NOT_FOUND, or ERR_IO with
/// `errno` set; a failure is handed to the registered failure handler.
mano_status_t mano_file_io_write(const char *path, size_t path_size,
                                 const uint8_t *data, size_t data_size);

/// The text form of `write`, for a manifest or document held as text.
/// @return The status of `write`.
mano_status_t mano_file_io_write_text(const char *path, size_t path_size,
                                      const char *text, size_t text_size);

/// The form of `write_text` for a file whose loss degrades the game instead of
/// breaking it: a failure is not handed to the failure handler, so a full or
/// read-only disk opens no dialog per retry.
/// @return The status of `write`.
mano_status_t mano_file_io_write_text_quiet(const char *path, size_t path_size,
                                            const char *text, size_t text_size);

/// Writes through a sibling temporary file so an interrupted save cannot
/// truncate the previous copy: the bytes land in a staging name built like
/// `mano_file_temp_path`, which is then renamed over
/// `path`. A failed write or rename removes the staging file.
/// @return OK, ERR_INVALID for a link target, ERR_ALLOC when staging cannot be
/// named, or the failing status.
mano_status_t mano_file_io_write_atomic(const char *path, size_t path_size,
                                        const uint8_t *data, size_t data_size);

/// The text form of `write_atomic`, for manifests and documents.
/// @return The status of `write_atomic`.
mano_status_t mano_file_io_write_atomic_text(const char *path, size_t path_size,
                                             const char *text,
                                             size_t text_size);

/// Streams `source` into `destination`, creating or truncating the latter;
/// `destination` must differ from `source` or the copy sees an empty source.
/// @return OK, ERR_INVALID for NULL paths, ERR_NOT_FOUND, or the failing open,
/// read or write status.
mano_status_t mano_file_io_copy(const mano_file_path_pair_t *paths);

/// The streaming form of `copy`, kept for callers that spell it out.
/// @return The status of `copy`.
mano_status_t mano_file_io_copy_stream(const mano_file_path_pair_t *paths);

/// Removes the file or the empty directory at `path`.
/// @return OK also when the path was already absent, or the failing status.
mano_status_t mano_file_io_remove(const char *path, size_t path_size);

/// The form of `remove` for an entry another process can legitimately hold, so
/// skipping it is the intended outcome.
/// @return The status of `remove`, without reporting it.
mano_status_t mano_file_io_remove_quiet(const char *path, size_t path_size);

/// Removes a directory and everything inside it; an absent directory counts as
/// success.
/// @return OK, or the first failing status, which abandons the rest of the
/// tree.
mano_status_t mano_file_io_remove_tree(const char *path, size_t path_size);

/// The whole-tree form of `remove_quiet`; a half-deleted tree stays out of the
/// error dialog.
/// @return The status of `remove_tree`, without reporting it.
mano_status_t mano_file_io_remove_tree_quiet(const char *path,
                                             size_t path_size);

/// Renames `source` to `destination`, replacing an existing file there. It is
/// the staging swap's primitive, so a failure is not handed to the failure
/// handler: the caller rolls the staging back itself.
/// @return OK, ERR_INVALID for NULL paths, or the failing status.
mano_status_t mano_file_io_rename(const mano_file_path_pair_t *paths);

/// Creates `path` and every missing parent it passes through. An existing
/// directory is success.
/// @return OK, ERR_INVALID for an empty path, or the failing status.
mano_status_t mano_file_io_make_dir(const char *path, size_t path_size);

/// `make_dir` succeeds on an existing directory, so this is the only atomic
/// answer to "did I just claim this name".
/// @param created Receives false when the directory already existed.
/// @return OK, ERR_INVALID for an empty path or a NULL out parameter, or the
/// failing status.
mano_status_t mano_file_io_make_dir_exclusive(const char *path,
                                              size_t path_size, bool *created);

#endif // MANO_ENGINE_PLATFORM_FILE_IO_H
