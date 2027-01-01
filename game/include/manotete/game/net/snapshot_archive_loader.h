#ifndef MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H
#define MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/archive_types.h"
#include "manotete/game/net/protocol_script_types.h"
#include "manotete/game/net/snapshot_archive_loader_types.h"

/// Reads the script id from `snapshot.json` bytes, checking its path safety.
/// @return OK when the manifest is well formed and `out` receives the id
/// (caller frees it).
mano_status_t mano_snapshot_manifest_id(const uint8_t *bytes, size_t size,
                                        char **out);

/// Validates one `data/` archive entry, checking rel safety, size limits and
/// duplicates before recording it in `scan`.
/// @return OK, or a `MANO_SCRIPT_ERROR_*` reason code.
uint8_t mano_snapshot_take_data(const mano_archive_entry_t *entry,
                                mano_snapshot_archive_scan_t *scan);

/// Reads and validates the archive at `path`, filling `scan` on success.
/// @return OK, or a `MANO_SCRIPT_ERROR_*` reason code.
uint8_t mano_snapshot_scan_archive(const char *path, size_t path_size,
                                   mano_snapshot_archive_scan_t *scan);

/// Extracts every `data/` member of `scan` below `root` and loads its script
/// document, returning the number of spoken lines in `*out_lines`.
/// @return OK, or a `MANO_SCRIPT_ERROR_*` reason code.
uint8_t mano_snapshot_extract(const mano_snapshot_archive_scan_t *scan,
                              const char *root, size_t root_size,
                              uint32_t *out_lines, uint32_t *out_scenes);

#endif // MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H
