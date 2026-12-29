#ifndef MANO_GAME_RECORDING_PACKAGE_JSON_IO_H
#define MANO_GAME_RECORDING_PACKAGE_JSON_IO_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"

/// Shared JSON I/O for package definition and manifest files; every failure
/// fills `*error` with the localized package error key for the failing stage.
typedef struct mano_package_json_io mano_package_json_io_t;

/// Creates a reader/writer with reusable buffers; NULL on allocation failure.
mano_package_json_io_t *mano_package_json_io_create(void);

/// Releases `io`; NULL is a no-op.
void mano_package_json_io_destroy(mano_package_json_io_t *io);

/// Reads `name` inside `directory` as a JSON object, replacing `out`.
/// @param error Optional owned localized error text on failure; caller frees.
bool mano_package_json_io_read_json(mano_package_json_io_t *io,
                                    const char *directory,
                                    size_t directory_size, const char *name,
                                    size_t name_size, mano_json_t **out,
                                    char **error);

/// Writes `root` as indented JSON into `directory/name`, replacing its contents
/// in one atomic rename.
bool mano_package_json_io_write_json(mano_package_json_io_t *io,
                                     const char *directory,
                                     size_t directory_size, const char *name,
                                     size_t name_size, const mano_json_t *root,
                                     char **error);

/// Creates `directory` and every missing parent.
bool mano_package_json_io_ensure_directory(mano_package_json_io_t *io,
                                           const char *directory,
                                           size_t directory_size, char **error);

#endif // MANO_GAME_RECORDING_PACKAGE_JSON_IO_H
