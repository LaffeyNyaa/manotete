#ifndef MANO_GAME_SCRIPT_SNAPSHOT_PACKER_H
#define MANO_GAME_SCRIPT_SNAPSHOT_PACKER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/script/room_snapshot.h"
#include "manotete/game/script/snapshot_packer_types.h"

/// Packs a room snapshot: it plans the files the host's publishing rules
/// require, writes the documents from the loaded models and assembles one ZIP
/// within the bounds the room server enforces.

/// @param characters Borrowed character array.
/// @param count Number of characters.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @return Borrowed matching character, or NULL when none or the id is empty.
const mano_character_t *
mano_snapshot_packer_find_character(const mano_character_t *characters,
                                    size_t count, const char *id,
                                    size_t id_size);

/// @param character Character whose expressions are searched.
/// @param wanted Borrowed expression or sprite name.
/// @param wanted_size Byte count of `wanted`.
/// @return Borrowed matching expression, or NULL when none or empty.
const mano_expression_t *
mano_snapshot_packer_matched_expression(const mano_character_t *character,
                                        const char *wanted, size_t wanted_size);

/// Collects each character the script speaks through or carries as an actor,
/// in first-reference order without repeats.
/// @param script Read-only script whose lines name the cast.
/// @param characters Borrowed character array.
/// @param count Number of characters.
/// @param out Receives borrowed references, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_snapshot_packer_referenced_characters(
    const mano_script_document_t *script, const mano_character_t *characters,
    size_t count, mano_character_ref_list_t *out);

/// Selects the asset files the snapshot needs.
/// @param script Read-only script.
/// @param bound_map Bound map, or NULL.
/// @param characters Borrowed character array.
/// @param count Number of characters.
/// @param out Receives distinct planned files, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_snapshot_packer_plan_files(
    const mano_script_document_t *script, const mano_map_t *bound_map,
    const mano_character_t *characters, size_t count,
    mano_room_snapshot_file_list_t *out);

/// @param writer Accumulator to inspect.
/// @return True once the build recorded a failure status.
bool mano_snapshot_packer_failed(const mano_snapshot_writer_t *writer);

/// Adds the snapshot's own documents: root manifest, script, bound map and
/// every referenced character.
/// @param writer Caller-owned accumulator.
/// @param script Read-only script.
/// @param bound_map Bound map, or NULL.
/// @param characters Borrowed character array.
/// @param count Number of characters.
/// @return True when every document was packed.
bool mano_snapshot_packer_add_snapshot_documents(
    const mano_snapshot_writer_t *writer, const mano_script_document_t *script,
    const mano_map_t *bound_map, const mano_character_t *characters,
    size_t count);

/// Reads one planned file from the packer's store and packs it, leaving an
/// optional file out when the library lacks it.
/// @param writer Caller-owned accumulator.
/// @param source Read-only library copy.
/// @param item Planned file to read.
void mano_snapshot_packer_add_snapshot_file(
    const mano_snapshot_writer_t *writer,
    const mano_room_snapshot_source_t *source,
    const mano_room_snapshot_file_t *item);

/// Writes the accumulated entries to one ZIP and checks the result against the
/// room server's size bound.
/// @param writer Read-only accumulator.
/// @param output_path Borrowed destination path.
/// @param output_path_size Byte count of `output_path`.
/// @return The build outcome naming the output on any write failure.
mano_room_snapshot_result_t
mano_snapshot_packer_write_archive(const mano_snapshot_writer_t *writer,
                                   const char *output_path,
                                   size_t output_path_size);

#endif // MANO_GAME_SCRIPT_SNAPSHOT_PACKER_H
