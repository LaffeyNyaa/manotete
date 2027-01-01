#ifndef MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_H
#define MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_import_io_types.h"

typedef struct mano_store mano_store_t;
typedef struct mano_script_document mano_script_document_t;

/// Restores every file a half-finished commit replaced, in reverse order so a
/// restore never lands a file this commit had already overwritten.
/// @param writes Caller-owned rollback copies the commit recorded.
void mano_package_import_io_rollback_writes(
    const mano_pending_write_list_t *writes);

/// Reads an archive and validates the manifest shape every import relies on.
/// @param data Store holding the library; must not be NULL.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param entries Receives the owned entry list on success.
/// @param parts Receives the owned manifest sub-objects on success.
/// @return True when the manifest was well formed.
bool mano_package_import_io_read_package_manifest(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, mano_archive_entry_list_t **entries,
    mano_manifest_parts_t *parts);

/// Validates an imported name the way every user-facing import does.
/// @param data Store holding the library; must not be NULL.
/// @param destination Borrowed trimmed name to test.
/// @param destination_size Byte count of `destination`.
/// @return OK when the name is usable, else a failed result with the localized
/// reason.
mano_script_package_result_t mano_package_import_io_validate_import_name(
    const mano_store_t *data, const char *destination, size_t destination_size);

/// Reads the map id and target map name out of a v1 manifest.
/// @param map_root Read-only JSON object; may be NULL.
/// @param out Receives the owned ids, replacing its contents.
void mano_package_import_io_read_map_ids(const mano_json_t *map_root,
                                         mano_imported_map_ids_t *out);

/// Collects every asset the v1 manifest names, keeping each relative path
/// unique and refusing one that leaves the package's own tree.
/// @param assets_root Read-only JSON array.
/// @param entries Read-only archive entry list.
/// @param payloads Caller-owned payload list the assets are appended to.
/// @return True when every named asset was well formed and present.
bool mano_package_import_io_collect_import_assets(
    const mano_json_t *assets_root, const mano_archive_entry_list_t *entries,
    const mano_package_payload_list_t *payloads);

/// Collects every `data/` entry of a v2 package as one payload.
/// @param entries Read-only archive entry list.
/// @param payloads Caller-owned payload list the entries are appended to.
/// @return True when every path stayed inside the package tree.
bool mano_package_import_io_collect_tree_payloads(
    const mano_archive_entry_list_t *entries,
    const mano_package_payload_list_t *payloads);

/// Moves the imported document and its assets from their packaged id to the
/// name this library stores them as, refusing a voice path that leaves the
/// library.
/// @param imported Document before its ids are rewritten.
/// @param payloads Payloads whose paths are rewritten in step.
/// @param old_id Borrowed old script id.
/// @param old_id_size Byte count of `old_id`.
/// @param destination Borrowed target script id.
/// @param destination_size Byte count of `destination`.
/// @param old_map_id Borrowed old map id, or NULL.
/// @param old_map_id_size Byte count of `old_map_id`.
/// @param new_map_id Borrowed new map id, or NULL.
/// @param new_map_id_size Byte count of `new_map_id`.
/// @return False when a rewritten path is unsafe or an id is not one folder.
bool mano_package_import_io_rewrite_imported_paths(
    const mano_script_document_t *imported,
    const mano_package_payload_list_t *payloads, const char *old_id,
    size_t old_id_size, const char *destination, size_t destination_size,
    const char *old_map_id, size_t old_map_id_size, const char *new_map_id,
    size_t new_map_id_size);

/// Adopts the destination ids for the document and its payloads.
/// @param imported Document before its ids are rewritten.
/// @param payloads Payloads whose paths are rewritten in step.
/// @param destination Borrowed target script id.
/// @param destination_size Byte count of `destination`.
/// @param old_map_id Borrowed old map id, or NULL.
/// @param old_map_id_size Byte count of `old_map_id`.
/// @param new_map_id Borrowed new map id, or NULL.
/// @param new_map_id_size Byte count of `new_map_id`.
/// @return False when a rewritten path is unsafe.
bool mano_package_import_io_adopt_import_names(
    const mano_script_document_t *imported,
    const mano_package_payload_list_t *payloads, const char *destination,
    size_t destination_size, const char *old_map_id, size_t old_map_id_size,
    const char *new_map_id, size_t new_map_id_size);

/// Repoints snapshot documents inside a v2 package at the destination folder.
/// @param payloads Payloads whose JSON documents are rewritten in place.
/// @param destination Borrowed target script id.
/// @param destination_size Byte count of `destination`.
/// @param old_id Borrowed packaged script id.
/// @param old_id_size Byte count of `old_id`.
void mano_package_import_io_rewrite_snapshot_payloads(
    const mano_package_payload_list_t *payloads, const char *destination,
    size_t destination_size, const char *old_id, size_t old_id_size);

/// Stores the imported document and its assets into the staging directory.
/// @param temporary_dir Borrowed staging directory.
/// @param temporary_dir_size Byte count of `temporary_dir`.
/// @param payloads Payloads to write.
/// @param imported Document used when the package carried no script.json.
/// @param destination Borrowed target script id.
/// @param destination_size Byte count of `destination`.
/// @return True when every file landed.
bool mano_package_import_io_assemble_import(
    const char *temporary_dir, size_t temporary_dir_size,
    const mano_package_payload_list_t *payloads,
    const mano_script_document_t *imported, const char *destination,
    size_t destination_size);

/// Commits each staged file over its final path, rolling back replaced files
/// when a write fails.
/// @param data Store owning the user directory; must not be NULL.
/// @param temporary_dir Borrowed staging directory.
/// @param temporary_dir_size Byte count of `temporary_dir`.
/// @param payloads Payloads to commit.
/// @param destination Borrowed target script id.
/// @param destination_size Byte count of `destination`.
/// @return True when every file landed.
bool mano_package_import_io_commit_import(
    const mano_store_t *data, const char *temporary_dir,
    size_t temporary_dir_size, const mano_package_payload_list_t *payloads,
    const char *destination, size_t destination_size);

#endif // MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_H
